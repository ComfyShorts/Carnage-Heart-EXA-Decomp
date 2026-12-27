# Story Mode

What the game's Story Mode is made of, mapped from the Ghidra export. Addresses are
PSP addresses (an EBOOT file offset is address − 0x08804000). Everything here is read
from your EBOOT and disc at run time; nothing in this file is game data beyond names
and numbers.

Status: being ported; what is real and what is a stand-in is listed at the end.

## Structure

Story Mode is one linear list of **85 steps** (`CScenarioInfoDataBase`, table at
`0x08c2a344`, 0x56 entries of 0x28 bytes; entry 85 is a debug step). There are no
branching routes. The current step is the first word of the story save block;
`GoNextStep` (`FUN_08a69700`) adds one (up to 0x54).

| Offset | Field (accessor) | Notes |
|---|---|---|
| +0x00 | script file (`GetScriptFilePath` `FUN_08a69784`) | `adv/scenarioNN.chs`, `adv/tutorial_X.chs`, `adv/missionNN.chs`; none on title steps |
| +0x04 | first script id (`GetScriptIDFirst` `FUN_08a69804`) | `scenario01`, `tutorial01a`, `mission01` |
| +0x08 | `IsLecturePart` `FUN_08a698e4` | 1 for steps 0-45 (the lesson half), 0 after |
| +0x0C | `IsHideScriptBeforeBriefing` `FUN_08a69964` | 1 on lesson and mission steps: their script becomes the hub's briefing |
| +0x10 | `IsTitleMode` `FUN_08a699e4` | 1 on chapter title cards |
| +0x14 | `GetStoryIndex` `FUN_08a69af4` | lesson day (1-13) or mission group (14-20), -1 else |
| +0x18 | `GetStoryTitle` `FUN_08a69b74` | "Progress :Chapter 1" (the second form skips "Progress :") |
| +0x1C | `GetFileSetName` `FUN_08a69d2c` | a preload group (`story01_adv`, `lecture01_adv`, `mission01`) |
| +0x20 | `GetChapterTitlePicture` `FUN_08a69c0c` | `adv/chpt_NN.gim` on title steps |
| +0x24 | the next step | |

The kinds of step:

- **Chapter title cards** (20, `adv/chpt_01`-`20.gim`), e.g. steps 0, 4, 8.
- **Story scenes** (`adv/scenario01`-`41.chs`).
- **Lessons** "Lesson Day 1"-"13" (`adv/tutorial_a`-`m.chs`), steps 2-44.
- **Missions** (`adv/mission01`-`11.chs`), steps 48-83: "Executing Vengeance",
  "Assault at Midnight", ... "Risking Life and Limb".

## Flow

- **New Game.** The entrance's mode menu → phase 0xC (`FUN_088d4e64` /
  `FUN_088d628c`): fade to black, game mode 1. The scene manager (`FUN_088d3xxx`)
  calls the mode switch `FUN_088d3d80` with 0: the story save block and others are
  reset (`FUN_0895ddd4`, `FUN_08918cb0`, `FUN_0882f64c`, the value at `+0x2B28` = -1),
  then a **`CTutorialFlow`** (`FUN_08ae0df0`, 0x34 bytes) of type 1 is pushed. Mode 3
  continues a loaded story (type 2 or 4).
- **`CTutorialFlow`** (Update `FUN_08ae1938`) runs one child flow at a time and, when
  it finishes, moves to the next step:
  - a script step → `moveAdventurePart` `FUN_08ae1464`: a **`CStoryFlow`**
    (`FUN_08ab16b4`) with the step's script file, script id, chapter picture and
    progress title; the file set and the `story_adv` sound bank are loaded
    (`FUN_08ae179c`);
  - a lesson or mission step → `hideEventScriptBeforeBriefing` `FUN_08ae1668` stores
    the step's script in the save block as the briefing, then the **briefing hub**
    (`FUN_08ae1024` → `FUN_088926d0`, `CBriefingMngr`);
  - step 0x54 → the ending (`CEndingFlow` `FUN_0896864c`, update `FUN_08968758`:
    the sound stopped, `movie/ending.pmf` played by the movie player with skip mode
    0, Start only; the staff credits are in the movie), then mission 11 again and
    `CScenarioClearSaveFlow`
    (`FUN_08a68dc8`); the system data's "Story Mode completed" is set
    (`FUN_0889c408`).
- **The briefing hub** (`CBriefingMngr`, update `FUN_08892c1c`) is Story Mode's
  version of the Battle Mode top menu. Its items open: 0 `CLectureFlow` (lessons),
  1 `CDesignFlow` (OKE Configuration), 2 `CTeamFormationFlow`, 3 `CBattleSelectFlow`,
  4 `CShopFlow`, 5 `CSystemMngr` (System Menu), 7 `CBriefingPresetFlow`. Items 1, 2
  and 4 are the screens Battle Mode already uses. The menu (`FUN_08894664`) lists
  the six ids at `0x08bfe330` with the Battle Mode buttons (parts 0x87 + id,
  0x8D + id), text id + 4 and help id + 10 of `0x08c7a6b0` (`FUN_08894300`); an item
  shows when its menu limit (group 0, `FUN_0895e2fc`) is 1, with the "new" mark when
  it is 2, and choosing it turns 2 into 1 (`FUN_0893b748`). A new story has only
  Lesson; the lessons' scripts unlock the rest (op 0x10, flag 0x40000000).
- When a child of the hub ends, the game-common word `+0x45D4C` (`FUN_0889e214`,
  set by `FUN_0889e170`) says the step is done: the hub ends and `CTutorialFlow`
  goes to the next step. Two kinds of child set it: a lesson finished
  (`FUN_08934480`) and a won mission battle (`FUN_08818ff0`: result 1 at
  `+0x45D24`, the stage between 0x40 and 0x4A, the step not a lesson's).
- **Missions.** The scene before a mission picks its record (op 0x10 with flag
  0x80000000, through the table at `0x08c7d280`: `scenario21` sets 0x33 → record 38)
  and hides the mission's briefing on Battle → Mission (op 0x1F on menu 0x34,
  `mission01`). Battle → Mission (`CBattleSelectFlow` kind 4, `FUN_08880bc4`) opens
  `CBattleMissionFlow` and its manager (`CBattleMissionMngr`, `FUN_0881a26c`): the
  hidden briefing plays from the step's script file over the mission screen, then
  the player picks a team (Select Team) and starts (Start Mission, "Start mission?").
  The screen's windows (the mission info window the briefing points at, the rules,
  the team card and the stage pictures) are in `docs/screens.md`, "Mission (Story
  Mode)". Until 2026-12-07 the port skipped the screen: it played the briefing over
  Battle's menu and went straight to the team list.
- **CEventScriptField menus.** Op 0x1F / 0x20's menu numbers are screens: 10 the
  hub ("This is the Main Menu"), 0x14 the Lesson card screen, 0x1E-0x23 OKE
  Configuration and its parts (0x21 the chip editor, whose keys are chip ids:
  `fight`, `button_detect`, `turn`), 0x28-0x2A Team Formation (top, team cards,
  members), 0x32 Battle, 0x33 Test Program, 0x34 Mission, 0x35 Battle Arena, 0x3C
  Shop, 0x46 the System Menu, 0x50 the replay camera, 0x5A the chip editor's sample
  programs. A script hidden on a screen plays when the screen opens.
- **Lessons** (`CLectureFlow` `FUN_0893554c`, steps 2-44, `adv/tutorial_a`-`m.chs`,
  one file a day). They are interactive tutorials across the screens: the day's
  first script is hidden on the hub and points at Lesson; each script hides the next
  on the screen it sends the player to (`tutorial01a` → Lesson 0x14, `tutorial03b`
  → Mission 0x34 with a lesson battle record, `tutorial04c` → the chip editor's
  keys), highlights a rectangle (op 0x29, cleared by 0x2A), names a button (0x25 /
  0x27, cleared by 0x26 / 0x28) and limits input to one control (0x2D sets
  `+0x2B28`, 0x2E clears it). Lesson battles use records 0-37
  (`preset/lecture/oke_lNN_n.bin`); `tutorialNN_succeed` / `_fail` follow the result.
  The lesson states (op 0x10 flag 0x10000000, nibbles at `+0x88`) and the cleared
  flags (`+0xBC`) say which cards are offered; finishing a day sets the step-done
  word (`FUN_08934480`).
- **The lesson cards** (`CLectureCredit`, `FUN_08934024` .. `FUN_08934748`): 49
  records of 0x24 bytes at `0x08c80f00`: `+0` the lesson number (2-50), `+4` the
  title ("OKE Overview"), `+8` the bits a done card has (1 for all), `+0xC` a battle,
  `+0x10` the state byte (filled in as read), `+0x14` the script file, `+0x18` the
  first script, `+0x1C` the last (`tutorialNN_succeed` for a battle), `+0x20` the
  file set (`lectureNN_adv`). Lesson number n is card `0x08c7d190[n - 1]`. Op 0x10
  flag 0x10000000 sets (5) or ORs (6) the card's offered word with the value's high
  nibble and its state with the low one; with value 1 and the card now done, the
  player shows "Completed Lesson: %s" (`FUN_088e44bc`). The op 0x12 test
  (`FUN_088e41e4`) reads slot n - 1 directly. Every script's end calls ReportEnd: the
  card whose last script it is ends (mode `+0x18C` 0, lesson `+0x190` -1), and
  when every card of the day's file is done (`FUN_089348f0`, a switch by step that
  is the same as "the cards of the step's script file") the step is done.
- **The Lesson card screen** (`CLectureMngr`, Initialize `FUN_08936d50`, input
  `FUN_0893834c`, draw `FUN_08938d80`): the listed cards two to a row, the right two
  columns of the screen (x = 480 - 2 x 162 + 162 column, y = 0x88 - 51/2 + 51 row
  from the middle row); `lc_wnd_b` / `lc_wnd_l` (done), the title at (4, 6) and the
  lesson icon `lc_ico_1` / `lc_ico_2` at (118, 25); the cursor `lc_cur` (0x9F x 0x30)
  moves a row either side of the middle before the rows slide (0.3 s); help 0x18.
  Circle starts the card (asking 0x1B "Start over?" or 0x19 when a lesson is taken):
  mode 2 the first time, 1 a review (the player's local 10, which skips the state
  ops), the hidden scripts emptied, the card's first script played on the screen;
  square asks 0x1C and stops the lesson taken; cross leaves. On a mission step the
  mission is kept at `+0x2B30` while a lesson is taken and put back after.

## Scene scripts (`.chs`)

68 files in `adv/` (`scenario00`-`42`, `tutorial_a`-`m`, `mission01`-`11`, `test`),
376 scripts in all. Loaded by `CEventScriptAnalysis::Load` (`FUN_088deef0`):

| Offset | Meaning |
|---|---|
| +0x00 | `"CHS "` `"1.10"` |
| +0x08 | script count |
| +0x10 | script table: (name offset in the string pool, first word index) pairs |
| +0x14 | the word stream (u32) |
| +0x1C | the string pool (Shift-JIS; the text on this disc is English) |

A script is a stream of opcodes, each followed by its arguments: an integer word or a
string-pool offset. The argument counts below are the player's (`CEventScriptWnd`
update `FUN_088e6e30`); with them every script on the disc decodes to its end marker.
(The load-time pass `FUN_088e1864` only looks for a few side effects and isn't a
reliable argument table.)

| Op | Args | Meaning (from the player, `FUN_088e6e30`) |
|---|---|---|
| 0x00 | | end of script |
| 0x01 | s | a line of text (`"\\"` waits) |
| 0x02 | s | the speaker's name |
| 0x03 | s i | a portrait `adv/chr/*.gim`: slot = flags & 0xF (3), place & 0xF00 (0 centre, 0x100 right, 0x200 left), 0x4000 fades in |
| 0x04 | i | move a portrait (slot, place) |
| 0x05 | i | hide a portrait (slot; 0x4000 fades out) |
| 0x06 | s i | a background `adv/bg_*.gim` / `adv/ev*.gim`: 0x4000 fades from black, 0x2000 from white |
| 0x07 | i | hide the background |
| 0x08 / 0x09 | i | shake the background (1 on, 2 off) / its tint colour |
| 0x0A | | show the page |
| 0x0B | i i | play music track N |
| 0x0C | i i | stop music: flags (0x4000 fade), milliseconds |
| 0x0D | i | the message window's style: 1 normal, 2 none, 3 full screen |
| 0x0E | s | a voice `voice/<who>/<id>.at3` (in `voice.dat`) |
| 0x0F | | the end of a message (the voice stops) |
| 0x10 | i i i | a variable: op (5 set, 6 OR, 1-4 add / sub / inc / dec), flags \| index (0x80000000 battle mission, 0x40000000 menu limit, 0x20000000 parts stock, 0x10000000 lesson state, none the script's own), value |
| 0x12 / 0x13 / 0x14 / 0x15 | i i i / i i i / / | if / else-if / else / end-if (a stack of 16 levels) |
| 0x1A | i | a sound effect: row & 0xFFFF, volume % in the high half |
| 0x1B | | stop all the sound effects (`FUN_08b27a60`): each fades with its own release |
| 0x1C | i | wait N frames |
| 0x1D | i i | shake a portrait for N frames |
| 0x1F | i i i s | hide a script on a menu point: menu, key, -, script id (`CEventScriptField`) |
| 0x20 | i i | remove it: menu, key |
| 0x21 | s i | a notice ("Avispa added.") with a jingle; one with its own jingle (1 or more) stops the sound effects first |
| 0x22 | i | what the end does: 1 asks to read the tutorial again |
| 0x25 / 0x26 | s i / | a lesson label / clear |
| 0x29 / 0x2A | i i i i / | a lesson highlight rectangle / clear |
| 0x2B / 0x2C | i | the current OKE card / the battle team becomes that card alone (team 0's member 0 = card v, members 1-2 emptied, spots kept; cards 1-32). `tutorial03_succeed` moves both to card 2, the card Software Setup programs (battle.md, "The Software Setup card") |
| 0x2D / 0x2E | i / | set / clear the save block's `+0x2B28` |
| 0x2F | | show the page (variant) |

The pictures: message windows `adv/ad_win*.gim`, `ad_chr*`, `ad_bmen*`, `ad_bak00`;
backgrounds `adv/bg_*.gim` (27 plus variants); event pictures `adv/ev*.gim` (14);
portraits `adv/chr/chr_<who><n>_<face>.gim` (226); lesson slides `adv/lc_*.gim` (284).

## Battles

`CBattleMissionFlow` (`FUN_088185d8`, `buildBattle` `FUN_08819478`) builds the battle
from the save block's current battle (`+0x2B2C`) through
`CBattleMissionDataBase::GetBattleInfoScenarioCurrent` (`FUN_08836bd0` →
`FUN_08836ed4`): 49 records of 0x3D0 bytes at `0x08c6b110`, named "Battle Mission
1"-"49" (`0x08c6b040`), filled into the same `CBattleSettingInfo` the arena uses.

| Offset | Field |
|---|---|
| +0x00 | stage (`CPresetStage`, 26-74) |
| +0x08 | enemy count (1-3) |
| +0x0C | three enemy designs of 0x40 (`preset/lecture/oke_lNN_n.bin` for 0-37, `preset/mission/oke_mNN_n.bin` for 38-48) |
| +0x114 | time limit (float seconds: 30, 120, 180, 300) |

The battle itself is the one Battle Mode runs (`CBattleScene`, the chip interpreter).

## Save data

The story save block is `CScenarioModeDataBase` at `CCarnageHeart + 0x83570`, 0x2B80
bytes (`FUN_0889eac8`; constructor `FUN_0889d3a0`):

| Offset | Field |
|---|---|
| +0x0000 | current step |
| +0x0088 | 0x34 lesson states (two nibbles each) |
| +0x00BC | 0x34 lesson-cleared flags |
| +0x0198 | the hidden-script field (`CEventScriptField`) |
| +0x2B28 | the value ops 0x2D / 0x2E set (-1 in a new game) |
| +0x2B2C | the current battle mission (a record, 0-48; -1 none) |
| +0x2B34 | the briefing script path |
| +0x2B74 / +0x2B78 | the most OKE / team cards (2-32 / 4-16); a new story 2 / 4, 8 cards once a lesson opens Select OKE Card (`FUN_088e15e0`), the Shop's Other items add 6 cards / 4 teams; the port's card grids and team lists show this many in Story Mode (2026-12-13) |
| +0x2B7C | |

It is saved as **Story Data**, kind `S` (`CSystemMngr::GetSaveSize` `FUN_08ab8114`):
the version, the shared block (0x483A0) and this block, 0x4AF20 bytes plus the
version, icon `parts/icon/icon0_scenario.png`. Kind `T` (0x350 bytes, icon
`icon0_tutorial.png`) is a separate tutorial block.

## Relation to Battle Mode

Story Mode reuses most of what Battle Mode has ported: the save code (one more
kind), OKE Configuration, Team Formation and the Shop from the hub, the battle and
chip interpreter, and the music player. What is new is `CTutorialFlow`, `CStoryFlow`
with `CEventScriptWnd` (the scene player), the hub `CBriefingMngr`, the lessons
(`CLectureFlow`) and the mission records.

## Port status

Ported in `src/game/story.c` (the flow), `src/game/storydb.c` (the step list) and
`src/game/savedata.c` (the story block and Story Data).

### 1. New Game and the save flow

| Part | Real | Stand-in |
|---|---|---|
| Story Mode on the title | The mode menu's Story Mode ends the entrance and starts a new story (phase 0xC, `FUN_088d3d80` mode 0) | Phase 0xC's fade to black |
| New game | `CScenarioModeDataBase`'s reset (`FUN_0889d3dc`); mode 0's menu limits, parts stock and maps (`FUN_0895ddd4`, `FUN_08918cb0`, `FUN_0882f64c`); `loadPreset` (`FUN_08ae1090`): OKE cards 1 and 2 and team card 1 from `preset/lecture/` in the pack, and the battle teams | |
| The step list | All 85 steps from the EBOOT (`0x08c2a344`), walked as `CTutorialFlow::Update` does: an adventure part for chapter cards and scenes, the briefing for lessons and missions, the ending after step 0x54 | |
| Chapter cards | The step's `adv/chpt_NN.gim` from the disc, fading in over 0.5 s, circle, fading out over 1 s (`FUN_08ab2894`, `FUN_08ab296c`, `FUN_08ab2ad0`) | |
| "Save your progress?" | Asked before a chapter card that follows another step (`CStoryMngr` state 0, string 0x38 of `0x08c7a6b0`); Yes saves Story Data | The game's dialog (`FUN_088c0ba0`) is the port's Yes/No box. The game's save lets the player choose or name the file (`CSaveMngr` type 1, exec 5); the port saves to the file loaded, else `NEWDATA.CHE` |
| Story Data | Kind `S`: `ULJM05698S/<NAME>.CHE`, the version, the shared block and the story block, 0x4AF26 bytes; the SFO's title "Story Data" and the step's progress title; icon `icon0_scenario.png` | |
| Continue | Story Data or Battle Data, the kind's files, then the story resumes on its saved step (`FUN_088d3d80` mode 3, `CTutorialFlow` type 2): a scene or card, or the briefing for a lesson or mission step. A save made in a lesson keeps the lesson taken (`+0x18C`, `+0x190`) and the next script hidden on its screen (the field, `+0x198`), and the step's first script is hidden on the hub again (`FUN_08ae1668`), so the day's opening plays over the hub; the lesson goes on when the player opens the screen its script waits on (lessons 4 and 5: OKE Configuration) | Plain menus (see screens.md, "Save data") |
| The clear data | After the ending: Story Mode completed in the system data, step 0x53, mission 11's briefing and battle 0x30, then "Save cleared data?" (string 0x39) | |
| The ending | `movie/ending.pmf` from the disc (81.5 s, the staff credits), decoded and shown as the opening movie is (`movie.c`), after the music and voice stop; only Start skips it | |

### 2. The scene player

`src/game/scene.c`: `CEventScriptWnd` on one script of a `.chs` file, started by
`CStoryMngr` for every scene step.

| Part | Real | Stand-in |
|---|---|---|
| Scripts | Read from the disc (`CEventScriptAnalysis`: header, Seek by name, words and the string pool); every command with the player's argument counts; the if-stack | |
| Backgrounds and portraits | `CEventScriptPicture`: the disc's `adv/bg_*.gim`, `adv/ev*.gim`, `adv/chr/*.gim`; placed left / right / centred on the bottom edge (`FUN_088e0cec`); fades of 5% a frame from black or white (0x4000 / 0x2000), waited for (state 3); hiding, moving, shaking (ops 8, 0x1D) and tint (op 9) | |
| The message window | Style 1: `parts/bf/sd_wind1.gim` drawn as the game slices it (four rows: the tab with the name, the body; `FUN_088eb690`), the name at (7, 0xAC), up to 4 lines at (7, 0xC3) in colour 8 of the game's table (`0x08c480d0`), the blinking page cursor `parts/bf/sd_page0.gim` at (0x1CE, 0xFC). Style 3: the screen half-darkened and up to 12 lines at (6, 0x1C) in colour 0. Style 2: no window. A `"\\"` line shows the page | |
| Input | Circle: next page; square: remove the window until a button; L or R held: skip (no fades, waits or pages; "Skipping") | |
| The backlog | `CEventScriptLinkedLog` (`FUN_088e9134`, `FUN_088e9f68`): each page is logged as it turns, with its speaker, style and voice; up opens the log on the newest entry, up and down step through it, triangle plays the entry's voice again, circle (past the newest) or cross ends it, square removes the window | The game's list grows with the script; the port keeps the last 128 pages |
| The guide | The game's text (strings 0x29 / 0x2A, 0x2D / 0x2E in the backlog, 0x31 skipping, of `0x08c7a6b0`; the greyed items left out) on the window's last row, at y 0xF9 | Buttons as words ("Square:", shortened when the line is too long) instead of the icons |
| Waits, notices | Op 0x1C (frames); op 0x21 ("Avispa added.") with its jingle, closed with circle or cross | The notice uses the port's frame (`FUN_088c0ba0` isn't in the export) |
| Variables (op 0x10) | Set / OR of the current battle mission (table `0x08c7d280`), the parts stock (`0x08c7cab0`), the menu limits (`0x08c7c4c0`, groups as `FUN_0895e1cc`), the lesson states (part 5) and the script's ten variables; in a review only the lesson notice and the battle mission | |
| If (ops 0x12-0x15) | `FUN_088e40d0`: the lesson test, or the script's variables (==, !=, >, >=, <, <=, any bit; local 10 the review flag) | Local 9 (a system value) reads 0 |
| Hidden scripts (ops 0x1F / 0x20) | Stored on and removed from the menu points of the save (`CEventScriptField`, menu numbers `FUN_088df724`) | |
| Sound | Effects (op 0x1A) from the story bank (`seset_02adv`, opened with Story Mode); music and voices (part 4). Since 2026-12-27 an effect whose sample has loop marks (background sounds such as rows 121, 123, 134, 139, 148, 163, 164, 166) repeats until op 0x1B, a notice with its own jingle, a completed lesson's notice (`FUN_088e44bc`) or the end of the script (`FUN_08ab24c8`) stops it. Test `sound_scene_loop` | The game also fades the music for such a notice and brings it back after it (`+0x22bc`-`+0x22c4`): not ported. Compared with PPSSPP (2026-12-27) by recordings of `scenario02` and `scenario20`: the background sound of 02 repeats and stops after the same line, 20 sounds alike as far as PPSSPP's recording goes. Not compared: the other scenes, loudness, how long 02's sound takes to fade |
| Lesson commands (0x23-0x2A) | 0x29 / 0x2A highlight (part 5) | 0x23 / 0x24 (the pointer), 0x25-0x28 (button names) read and skipped |

### 3. The briefing hub and mission battles

`src/game/battle_menu.c` (`battle_menu_start_story`) and `src/game/battle.c`
(`battle_mode_start_story`): the Battle Mode screens and battle, in the hub's variant.

| Part | Real | Stand-in |
|---|---|---|
| The hub | The six items with the game's buttons, picture, text and help; which show and which are "new" from the save's menu limits; "new" cleared when chosen; cross does nothing (the hub has no way back) | The game's own hub layout (`FUN_08894664` places the list and a help window `FUN_088ffcac` differently) is the Battle Mode top menu's |
| OKE Configuration, Team Formation, Shop | The screens Battle Mode uses, on the story's cards, teams and stock | As in Battle Mode |
| Battle | Test Program, Mission, Battle Arena, Matchmaking (strings `0x08c79410`); Mission is enabled while the save has a mission | The arena lists the opponents the lessons have opened (`FUN_08807ce8`, 2026-12-25): 8 at first, then two more for each finished lesson with a battle from lesson 28 on |
| Battle's menu | Built each time Battle is opened, as `CBattleSelectFlow` is created anew (`setupTopMenu` `FUN_088838f8`): Mission is greyed, with help 0x15, while the mission word (`+0x2B2C`, `FUN_0889d708`) is below 0 (`FUN_08882d20`). On day 1 the word is set only inside a lesson, by the script that sends the player to Mission: `tutorial03b` (mission 0, played on Battle), `tutorial04d` (1) and `tutorial05c` (2), both played on OKE Configuration; each lesson's `_succeed` script sets it back to -1. `chexa-story-test --trace-day1` prints the word after each of day 1's scripts. An item is listed only when its menu word (`0x35` + item: Test Program, Mission, Battle Arena, Matchmaking; `FUN_0895e6e4`) is 1, or 2 with the "new" mark, which choosing it clears (`FUN_0893bb9c`); Story Mode never lists Matchmaking, Battle Mode never Mission. A new story starts with all four off; day 1's opening script `tutorial01a` turns on Mission's alone | The game's lesson highlight on an item (`FUN_0893c16c`, the table at `0x08c815f8`) isn't drawn |
| Mission | The game's mission screen (`CBattleMissionMngr`, PR 88): the briefing hidden on menu 0x34 plays over it (`adv/missionNN.chs`), once; Select Team / Start Mission, the team card, the mission's conditions, enemies and map, then "Start battle?" | The team rule checks are ported (PR 158), and the lesson guide's arrows show on its menu (2026-12-13); the windows have no slide-ins in the game (see screens.md, "Mission") |
| The mission battle | `buildBattle` from the record of `0x08c6b110`: stage `+0`, enemy count `+8`, designs `+0xC + 0x40 n` (`preset/mission/oke_mNN_n.bin`), spots `+0xCC + 4 n`, time limit `+0x114`; the chosen team on its spots; the battle and chip interpreter Battle Mode runs | The robots' side of the battle is Battle Mode's stand-in simulation (battle.md) |
| After the battle | A win on a mission's stage (0x40-0x4A) on a step that isn't a lesson's ends the hub, and the story goes on; a loss or draw goes back to the Battle menu | |
| System Menu | Its hidden script (menu 0x46) plays first; then `CSystemMngr`'s menu, the items the story's menu limits switch on (see screens.md "System Menu"): Save Game (the file list), Change Player Name, Title Screen | Load Game, Sound Levels, Backlight, Installed Data and the others |
| Lesson | The Lesson card screen (part 5) | |

`--story-step N` also runs the scenes and lesson days before step N for their
effects, so a mission step starts with its record, its hidden briefing and the
unlocked hub. `--battle-result win|lose|draw` ends every battle a second in, for
scripted runs:

```sh
B="--press 90 circle --press 120 down --press 140 circle"        # Battle, Mission
B="$B --press 220 circle --press 260 circle --press 300 circle"   # the briefing's pages
B="$B --press 400 circle --press 440 circle"                      # Kyle's Team, Start battle?
build/pc-m32/chexa-pc --disc DIR --startup --story-step 48 --battle-result win $B \
    --press 760 circle --frames 900          # scenario22 starts: the story goes on
```

### 4. Music and voices

| Part | Real | Stand-in |
|---|---|---|
| Scene music | Op 0xB fades out what plays over 0.2 s and starts BGM table row N, looping (`FUN_088e3808` → `FUN_0888c648`, `CSound::BGMPlay`; e.g. `scenario01` plays row 28, "Try and Error"); op 0xC fades it out over 0.2 s, or the given milliseconds with flag 0x4000 (`FUN_0888c7cc`); the music stops when a scene ends (`FUN_08b34f44`). The tracks are the disc's `sound/bgm/bgmNN.at3` through the port's music player (screens.md, "Music") | |
| The hub and battles | The hub plays the menu list (`FUN_0888d2ac`), the mission battles the battle list, as Battle Mode does | |
| Voices | Op 0xE plays `voice/<who>/<id>.at3` from `voice.dat` (ATRAC3plus, mono, 44.1 kHz) on its own audio channel (`src/game/voice.c`, through the same `sceAtrac` decoder as the music) at its speaker's volume (`FUN_08b37880`: 30 names at `0x08c4d95c`, matched after `voice/`, 0.6 for most and 0.5 for `ben` and `pal`); a new voice, the page turned (op 0xF) or the scene's end stops it; nothing plays while L/R skip; the backlog plays an entry's again | The game's voice player (`CAplSound`'s read thread) is the port's |

`chexa-story-test` also decodes `scenario01`'s first voice and checks it is speech
(mono, RMS and zero crossings), so a broken decoder path fails the test.

### 5. Lessons

`src/game/lesson.c`: `CLectureCredit` and the Lesson card screen; the hidden scripts
of the other screens play through `battle_menu_field` (`battle_menu.c`).

| Part | Real | Stand-in |
|---|---|---|
| The day's first script | Hidden on the hub (menu 10) and played over it when the hub opens | |
| The Lesson card screen | `CLectureMngr` from the hub's Lesson item: the listed cards (`0x08c80f00`, offered words at `+0xBC`) in table order, done or not (`lc_wnd_b` / `lc_wnd_l`, `lc_ico_1` / `lc_ico_2`, `lc_str_n` / `lc_str_c`), the title, the cursor on the lesson taken or the first card not done, its moves (left / right, up / down with the rows sliding, round past the ends on a fresh press), help 0x18, the Stop Lesson button (string 0x17, the square from `cm_btn_p` by `CKeyPicture`'s rectangle 3) while a lesson is taken, the questions 0x19 / 0x1B / 0x1C, starting and stopping a lesson; its hidden script (menu 0x14) plays when it opens and after a lesson script | The 3D drum: the game draws the cards as quads on a cylinder (rows past two from the middle recede); the port draws the five near rows flat and leaves the far ones out. The game's question box is the port's Yes/No box. The file set (`lectureNN_adv`) isn't opened: the pictures are read from the pack as used |
| Lesson states | Op 0x10 flag 0x10000000 (`FUN_088e435c`), the "Completed Lesson: %s" notice (`FUN_088e44bc`, string 0x3A), the op 0x12 test, the review flag (local 10) | |
| Scripts on other screens | Played over the screen as it opens: the System Menu (0x46), Battle (0x32), Test Program (0x33), Battle Arena (0x35), Shop (0x3C), Mission (0x34), OKE Configuration (0x1E), Select OKE Card (0x1F), Hardware (0x20; the CPU, armour and weapon lists as keys 2, 3, 4), Software (0x21) and a chip's settings by chip id, Customize (0x1E key 4), Emblems (0x22), Notes (0x23), Team Formation (0x28 on the top menu, 0x29 the team cards, 0x2A the members) | Not on screens the port lacks or doesn't reach: the replay camera (0x50), the sample programs (0x5A), the hardware keys 10 / 11 |
| Lesson battles | Battle's script sets the lesson's record (op 0x10 flag 0x80000000); Mission plays its script and builds the battle from records 0-37; after it the record's `_succeed` (a win) or `_fail` script (`+0x3BC` .. `+0x3C8`) plays | |
| The end of a lesson and a day | ReportEnd on every script's end; the day's last card done ends the briefing and the story goes on (`--story-step` applies earlier days with their states) | |
| Highlights (op 0x29 / 0x2A) | The game's rectangles, drawn as `CEventScriptWnd +0x140`: a window of `parts/bf/lc_cur_wind00` (the orange frame) that op 0x29 starts at half size in the rectangle's middle and grows to the whole of it (`FUN_088b3f40`) | The grow's time (0.15 s) and the frame's border (8) |
| Button names (0x25-0x28), the pointer (0x23 / 0x24) | Read | Not drawn |
| The lesson guide marks (0x2D / 0x2E; the old notes called it an input lock) | Op 0x2D n stores entry n - 1 at `+0x2B28`, 0x2E clears it. The entry picks a (group, item) pair from the EBOOT's table at `0x08c815f8` (the menu limit groups: 0 hub, 1 OKE Configuration, 2 Hardware, 3 Software, 4 Team Formation, 5 Battle and its screens, 6 Shop, 7 System Menu, 8 the battle menu). Nothing is locked: the menus draw a bobbing left arrow (`bf_u_arr0`) beside the item on the way to it (`FUN_0893c16c` -> `CTopMenuWnd::SetDrawGuide` `FUN_08ad7ac0`; buttons `FUN_08897248` / `FUN_08899078`), and the title bands show the circle button and a U-turn arrow when the item isn't on this screen (`FUN_0895ea0c` -> `CMenuTitleWnd +0x57C`, drawn by `FUN_089610ac` while no script window is up). `src/game/lesson_guide.c`, test `lesson_guide` (2026-12-13) | Not compared with PPSSPP. The battle menu (group 8) has no guide in the game either: its CLimitData builders (`FUN_0893b5f4`, items 0-0x11; `FUN_0893b69c`, item 0x12) store the guide flag (`FUN_0893a860`, read by `FUN_0893a850`), but the battle menu (`CBattleMenuWnd` `FUN_08835708`), the display modes (`FUN_0882c210`) and `FUN_0887bffc` read only the limits (`FUN_0893a7a0`), and no screen check of `FUN_0895ea0c` tests group 8 (checked 2026-12-13) |

`chexa-story-test` also replays every step's scripts and lists the step that unlocks
each chip (Story Mode offers no chip at first, `tutorial_a` the first three, all 52 by
`tutorial_m`; Battle Mode all of them), and checks the cards' program mark (the manual
lesson Agrios Manual, an Attack chip alone Auto, a blank program none).

`chexa-story-test` checks the card table (lesson numbers to cards, titles), a card
offered and done through the state op with its notice and tests, and day one ending
with its last card.

`--auto-scenes` skips every script on its own (pages and notices too), for scripted
runs through the lessons:

```sh
L="--press 60 circle --press 120 circle --press 200 cross --press 240 down --press 280 circle"
L="$L --press 360 cross --press 400 up --press 440 circle --press 520 circle --press 600 cross"
L="$L --press 640 down --press 680 circle --press 780 down --press 820 circle --press 920 circle"
build/pc-m32/chexa-pc --disc DIR --startup --skip-movie --story-step 2 --auto-scenes $L \
    --press 960 circle --battle-result win --press 1520 circle --frames 1600   # lessons 2 and 3
```

`chexa-story-test` (CTest `story_steps`) reads every step's script from the disc to
its end with the player's argument table (85 steps, 23,732 commands), checks the
chapter pictures are there and that a new story gets loadPreset's cards.

`--story-step N` (with `--startup`) starts a new game on step N, for screenshots:

```sh
build/pc-m32/chexa-pc --disc DIR --startup --story-step 0 --shot 60 orig/shots/story/01_chapter1.png --frames 65
C="--press 70 circle --press 90 circle"                    # Start Game, Story Mode
build/pc-m32/chexa-pc --disc DIR --startup --skip-movie $C --press 150 circle --press 250 circle \
    --press 300 circle --press 350 circle --shot 395 orig/shots/story/02_save_prompt.png --frames 400
build/pc-m32/chexa-pc --disc DIR --startup --story-step 1 --press 130 circle --press 200 circle \
    --shot 260 orig/shots/story/11_scene_talk.png --frames 265   # a page with a speaker
```

### 6. The later steps: cloud run (2026-12-13)

Every step and every mission was run in the cloud with scripted presses (CPU
renderer, no music: `sound/` wasn't staged). What was checked, and what wasn't:

| Check | Result |
|---|---|
| Each of the 85 steps starts with `--story-step N` (chapter picture, scene or briefing) | All 85 start |
| Each mission step (48, 53, 57, 59, 64, 69, 71, 75, 77, 81, 83): Mission screen, Select Team, Start Mission, Yes, the battle, a win (`--battle-result win`), then the story goes on | All 11 reach the battle and go on to the next steps; 83 goes on to 84 |
| Step 84 to the end: the last scene, the ending, "Save cleared data?" | The ending plays and Story Data is saved |
| Lesson days 7-13 (briefing steps 22, 26, 29, 33, 36, 40, 44): the hub, the Lesson card screen and the day's first lesson starting | All open; 25 to 49 cards listed; the first lesson's script starts |
| Playing a later lesson's tasks to the end (the scripts that wait on other screens) | Done 2026-12-25, see part 7 |
| Winning or losing a mission battle for real (not forced) | Done 2026-12-25, see part 7 |

Found on the way (not story bugs): maps 14, 15, 21 and 24 ask for floor pictures
`b03`, `b04`, `c03` and `c04` that the disc doesn't have (a log line only; the same
happens in Battle Mode). On days 12 and 13 the hub's Battle item is greyed while the
cursor starts on it (not compared with PPSSPP).

The mission route, with `--auto-scenes` (the briefing script skips itself), for any
mission step N:

```sh
P="--press 90 circle --press 130 down --press 160 circle"            # Battle, Mission
P="$P --press 260 circle --press 320 circle"                          # Select Team, team 01
P="$P --press 380 down --press 420 circle --press 500 circle"         # Start Mission, Yes
for f in $(seq 1000 100 2200); do P="$P --press $f circle"; done      # result, scenes
build/pc-m32/chexa-pc --disc DIR --startup --skip-movie --story-step N --auto-scenes \
    --battle-result win $P --frames 2400        # the log shows "[story] step N+1"
```

### 7. Playing it through (2026-12-25)

Every lesson day and every mission was played in the cloud with scripted presses.
**Not compared with PPSSPP.** What was wrong and is fixed:

| Found | Game | Fix |
|---|---|---|
| Lesson 49 couldn't go on | It hides its next script on the Energy and Engine Output gauges (menu 0x20, keys 10 and 11, `FUN_088f715c`, `FUN_088f744c`) and on the Hardware menu again when the gauge closes (`FUN_088f6748`) | `oke_menu.c` `show_hardware` |
| Lesson 27 looked stuck: the Shop it adds didn't show | The hub shows what its menu words say each time it comes back | `battle_menu.c` `open_mode_menu` |
| Scripts hidden on OKE Configuration or Battle only played after leaving to the hub and coming back | The game plays them each time the menu shows, also on coming back from one of its screens (`FUN_088be348`, `FUN_0888252c`) | `oke_menu_update`, `back_to_select` |
| Menus listed items the story hasn't opened | Every menu lists only the items whose menu word is on, "new" ones marked | See the table below |
| No Victory Points, wrong winners | See battle.md, "Conditions of the arena and Story Mode" | `battle_sim.c`, `battle_menu.c` |
| The arena said to choose a team before Select Team exists | It starts on the team of the last visit or the first one (`FUN_0880a51c`); Start Battle Arena is greyed when that team can't fight (`FUN_0880c0d8`) | `open_arena`, `arena_check` |

The menu words (`CMenuLimitDataBase`, 0 off, 1 on, 2 new):

| Words | Menu | Story Mode |
|---|---|---|
| 0x00-0x05 | The hub | Lesson first, the rest by lessons 2, 3, 4, 27 and 42 |
| 0x13-0x21 | Hardware (`FUN_088f9694`) | CPU first; Body, armour, weapons, options, Energy and Engine Output by lessons |
| 0x30-0x34 | Team Formation (`FUN_08ac58f0`) | Select Team and Register Member; lesson 42 adds Enter Team Name and Emblems. No lesson adds Transfer Team Data |
| 0x39-0x3E, 0x3F-0x41 | Test Program and its Map menu (`FUN_08828db8`, `FUN_088291cc`) | No Damage Settings or Conditions |
| 0x44-0x46 | Battle Arena (`FUN_0880d424`) | No Select Team before lesson 42 |

After a lost lesson battle the lesson's `_fail` script plays the first time only.

What was checked, and how:

| Check | Result |
|---|---|
| The 13 lesson days, each from its first script to the next chapter (CTest `story_day_2` to `story_day_44`, `tests/story_days.txt`) | All go on. The battles are won by `--battle-result win` |
| The 11 missions fought for real | All won, and the story goes on after each |
| Lessons 3-26 with real battles, a held stick and the fire button pressed again and again | Won: 3, 4, 5, 7, 9, 11, 13, 15. The others need a player |
| Lessons 32-49 with real battles and each lesson's example OKE | Won at least once: 32, 36, 37, 38, 41-45, 47, 49. Lesson 48's example lost all six (cause not found) |
| Lesson 27's arena battle | Gold medal, 60 points, nothing the second time |
| The camera lesson hidden in the replay camera editor (lesson 9, menu 0x50) | Hooked up, **not tested** |

`--story-oke PATH` puts a design of the disc in the story's team (up to three). With `NN`
in the path, each lesson's own: `--story-oke preset/lecture/oke_lNN_a.bin`.
