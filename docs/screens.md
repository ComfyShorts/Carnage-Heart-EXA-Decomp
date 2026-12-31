# The first screens

With `--startup`, the main loop now runs the root screen's first child, the entrance
(`src/game/entrance.c`). It draws the title screen and its two menus through CRender's
render list, using the game's own images from the "entrance" file set.

## What draws

| Screen | State |
|---|---|
| Company logo (`title/logo_a.gim`, ARTDINK) | Drawn for one frame at (112, 72), as in the game. An opaque black window is drawn over it the same frame, so the frame shows black (see below) |
| Opening movie (`movie/che_op.pmf`) | Plays with its sound, 39.6 s: black, the Natsume logo (from about 2.5 s), the CG intro, the title card. Any button stops it, as in the game (see "Opening movie" below). `--skip-movie` leaves it out |
| Title: `ti_back` in 4×2 tiles, `ti_title` at (70, 12) | Matches the original images |
| Top menu: Start Game / Continue / Network Play | Buttons, text, the fade and slide-in from the left, cursor highlight (additive), up/down |
| Mode menu: Story Mode / Battle Mode | Circle on Start Game slides the top menu out to the right and this one in from the left. Cross goes back |

Before the title, the start-up save check runs (see "Save data" below). Battle Mode
asks phase 9's question ("There are no tutorials in Battle Mode. Start anyway?",
design string 0x11) unless the system data says Story Mode was completed, then opens
the Battle Mode screens below with a new game's cards. Story Mode starts a new story
(see [story.md](story.md)). Continue offers Story Data or Battle Data, lists that
kind's saves and opens its mode on the one chosen. Network Play only logs a line: its
screens aren't ported.

### Why the logo frame is black

`CEntranceMngr` phase 3 lasts one update (`FUN_088d5bec` pops it and opens phase 4).
Its draw (`FUN_088d63b4`) draws `logo_a` first, then the window stack, and phase 3
pushed the full-screen colour window (`+0x68`, 480×272) with colour (0, 0, 0, 255).
`FUN_0888f264` fills the rectangle with that colour × opacity (1.0), which covers the
logo. The port follows that order. If the colour window's opacity turns out to be
animated somewhere not yet read, this would change. Opening phase 3 (`FUN_088d4a10`)
also sets up a 0.2 s fade from 255 to 0 in the manager (`+0x7C` .. `+0x91`, the time
from `DAT_08be7834`), but nothing in the entrance code reads those fields and the phase
is gone the next update, so the port leaves it out. The logos a PSP shows come from the
movie: the Natsume logo is its first picture after the black lead-in.

### Opening movie

Phase 4 (`FUN_088d5c20`) calls the movie player, `FUN_08b1d0ec("movie/che_op.pmf",
1, 0, 440, 253, 0)`, which holds the game thread until the movie ends, then opens
phase 0 (the title). The ending calls the same player with `movie/ending.pmf` and
skip mode 0 (`FUN_08968758`), which the port plays too (docs/story.md; `--story-step
85` starts on it).

The file is PSMF version 0015: a 2048-byte header (stream offset `+8`, 0x800; stream
size `+0xC`, 0x80D000; first and last time stamps 90000 and 3645552 at `+0x56` and
`+0x5C`) and an MPEG-2 program
stream in 2048-byte packs:

| Stream | What | A decoder needs |
|---|---|---|
| Video, PES `0xE0` | H.264 Main profile, level 2.1, 480×272, 29.97 pictures a second (time stamps 3003 apart), one reference frame, no B-frame reordering (picture order type 2); an access unit delimiter before each picture, the parameter sets in the stream | An H.264 decoder taking Annex B access units, YCbCr 4:2:0 to RGBA |
| Audio, PES `0xBD` | ATRAC3plus, 44100 Hz stereo, 744-byte frames of 2048 samples (about 128 kbit/s). The payload starts with 4 bytes (channel, 0, offset of the first frame starting in the packet); each frame has an 8-byte header (`0F D0`, then rate index << 13, channels << 10 and (size − 8) / 8, then four zeros) | An ATRAC3plus decoder |

The system libavcodec the music already uses (FFmpeg, LGPL-2.1-or-later, linked
dynamically) has both decoders (`h264`, `atrac3plus`), so the movie needs no new
dependency. The demuxing, the time stamps and the colour conversion are the port's own
(`src/platform/video.c`).

The game only uses `sceMpeg` (25 imports, `src/platform/video.c`); it reads the PSMF
header itself through `sceMpegQueryStreamOffset` / `sceMpegQueryStreamSize`, and
imports nothing from `scePsmf`. The player (`src/game/movie.c`):

| Game | What | Port |
|---|---|---|
| `FUN_08b1ca28`, `FUN_08b1cb08`, `FUN_08b1b2ec` | Open the file, read the header, seek to the stream | The same, with `sceIoOpen` |
| `FUN_08b1d0ec` | `sceMpegInit`, a ring buffer of 0x3C0 packets filled by `FUN_08b1b0d8` (whole packets from the file), `sceMpegCreate` with frame width 512, the AVC stream and the ATRAC stream on channel 0 | The same |
| `FUN_08b1e274` | Four picture buffers of 0x88000 bytes (512×272 RGBA); `sceDisplaySetMode(0, 480, 272)`; two frame buffers at the start of VRAM | The same |
| `FUN_08b1df28`, soundThread `FUN_08b1bba8` | An audio queue; the thread writes 2048-sample buffers with `sceAudioOutputBlocking` on channel 2 | An SDL thread on its own sceAudio channel, eight buffers |
| readThread `FUN_08b1bef0` | `sceMpegRingbufferPut` | On the game thread, once per vertical blank |
| displayThread `FUN_08b1c5c4`, `FUN_08b1c1e0`, `FUN_08b1b7fc` | One picture per vertical blank into the frame buffer not shown (`sceDmacMemcpy`, `sceDisplaySetFrameBuf`); more than two pictures off the audio it drops or repeats one | On the game thread: the next picture when the audio clock (what the channel is playing) reaches its time stamp, dropping to the newest only when more than two behind |
| `FUN_08b1b158` | Playback starts when both queues are full | The same |
| `FUN_08b1dafc`, `FUN_08b1c8a0`, `FUN_08b1c7e0`, `FUN_08b1c984` | The decode loop: `sceMpegGetAvcAu` / `sceMpegAvcDecode`, `sceMpegGetAtracAu` / `sceMpegAtracDecode`; at the end `sceMpegAvcDecodeStop` until no picture is left | The same |
| `FUN_08b1dafc` | Skip: in mode 1 (the opening) any of start, select, the d-pad, L, R, triangle, circle, cross, square; in mode 0 (the ending) start only. `sceMpegAvcDecodeFlush`, state 10, then SE 0xE at volume 1 | The same (`pad_pressed`) |
| `FUN_08b1bffc` | When `+0x28` holds a picture, draws it over the video at (`+0x34`, `+0x38`) pulsing once a second | Not ported: both movies pass none (the opening passes (440, 253) with no picture) |
| `FUN_088d4ae0` | Opening phase 4 turns the display off and resets CRender | The display shows nothing until the first picture; CRender takes the screen back at its next swap |

The log shows `[movie] movie/che_op.pmf ended after 1184 pictures (0 dropped), 39.62 s`,
or `skipped after N pictures` when a button stopped it. `chexa-movie-test` decodes a
movie without the game (CTest `movie_decode`; `--png N FILE` and `--wav FILE` write a
picture or the sound, which are game data, so keep them in `orig/`), and `movie_skip`
checks that circle stops the opening.

## Classes

| Class | Functions | In the port |
|---|---|---|
| Root screen | ctor `FUN_088f1d98`, update `0x088f1f64` | Black clear colour, starts the entrance (in `startup.c`'s main loop). The debug menu it opens afterwards (`CDebugMenu`, made by `FUN_08a60ac8`) opens with `--debug-menu`: the menu tree, ENTRANCE, DESIGN, BATTLE MODE, SOUND TEST (BGM / SE / VOICE, `debug_sound.c`) SYSTEM > PAD, SYSTEM > UTILITY > OSK and DIALOG TEST are ported, the other tools are not yet ([debug-menu.md](mod-features/debug-menu.md)) |
| Entrance screen (0x44) | ctor `FUN_088d2d30`, update `FUN_088d36e4`, `FUN_088d3560`, `FUN_088d35a4` | States 0–2: render node at priority 2, "entrance" file set, `CSystemMngr` in mode 0xD (the `CSaveMngr` start-up check, `savedata.c`), then `CEntranceMngr` |
| `CEntranceMngr` | init `FUN_088d6b40`, update `FUN_088d6360`, phases `FUN_088d4efc`, opens `FUN_088d448c`, draw `FUN_088d63b4`, title `FUN_088d6524` | Phases −1, 3, 4, 0, 5 and 2, 6 for Continue (stand-in menus, see "Save data"), and 0xC for Story Mode (ends the entrance; [story.md](story.md)) |
| `CEntranceWnd` (0x104) | create `FUN_088d7104`, update `FUN_088d7778`, input `FUN_088d7ac0`, draw `FUN_088d7efc`, open `FUN_088d7ce0`, close `FUN_088d7330`, done `FUN_088d7cac` | All of it. The cursor pulse (`FUN_0888f3d8` family) is approximated by a sine between 0.3 and 1. The labels are drawn 2 px lower than the draw's formula (y + dy -4 + (24 - 18) / 2) gives: measured on the owner's PPSSPP title shot (2026-12-05); no reason was found in the code |
| Colour window (0x70) | `FUN_0888eb80`, draw `FUN_0888f264`, colour `FUN_0888ec28` | Filled rectangle |
| `CWndStack` | push `FUN_08ae6234`, pop `FUN_08ae637c`, draw `FUN_08ae66d4` | Push/pop with active window, draw in order |
| Parts cache | `FUN_0888763c`, `FUN_08887834`, names at `0x08c79468` | `ui.c`: the names are read from your EBOOT's table (the five title entries are known without it). `parts/bf/%s.gim`, or `%s.gim` for names with a slash |
| `CPicture` | draw `FUN_08b08c78`, `FUN_08b08afc`, `FUN_08b08c14`, blend `FUN_08b08da4` (table `0x08c8d01c`) | `picture.c` |
| Texture manager / GIM | `FUN_08b1fd84`, `FUN_08b1fcf8`, `FUN_08b1fa24`, bind `FUN_08b581c4` | `picture.c`: idx4/idx8 with 8888 palettes, swizzled or linear, frames |
| `CFontMngr` / `FSTRING` | `FUN_08b14f70`, `FUN_08b15fb0` (size), `FUN_08b161d0` (draw), `FUN_08b164c4` (clip draw), `FUN_08b17054` (char class) | `font.c`: single-byte glyphs from `gothic8.gim`, Shift-JIS glyphs from `gothic16.gim`. Draw and ClipDraw follow the game in all four layout modes (2026-12-24: the jump tables at `0x08c8d148`-`0x08c8d1f4`: pen and line steps, the clip checks and the box's turn `FUN_08b16fac`, characters quarter-turned by the sprite corner), CR LF as one new line (`FUN_08b17168`), the hanging 、 and 。 in ClipDraw (`FUN_08b1710c`), no sprite for a map entry of 0 (the space). The sizes (`text_measure`, Draw's out sizes) are the port's mode-0 measure: the game's `FUN_08b16f18` leaves out the last spacing, not compared |
| `CDesignString` | `FUN_088c09bc`, table at `0x08c7a868` | `gamedata.c` reads the strings from your EBOOT at run time (`--elf`, default `orig/EBOOT.elf`). Without it the menus draw without text |
| Pad | `FUN_08b1ed50`, queries `FUN_08b0e974` / `ea34` / `ea94` / `eaf4` | `pad.c`, with a fixed repeat delay instead of the game's tables |

## Battle Mode screens

`src/game/battle_menu.c`, drawn with `src/game/ui.c`. After phase 9, the entrance hands
over to the scene `FUN_0882fba4` (mode 4 of `FUN_088d3d80`), which runs
`CBattleModeFlow` (`FUN_088372a0`). From there the port follows the game's flows:

| Screen | Game | Real | Stand-in |
|---|---|---|---|
| Phase 9 question | `FUN_088d4c84` / `FUN_088d5eb8` | Text (design string 0x11, "Yes" 5), circle on Yes goes on, No or cross stays; skipped when the system data's `+0x74` (`FUN_0889c400`, Story Mode completed) is set | "No" comes from `CBattleTestString` 32. The dialog is the game's `CDialogWnd` (2026-12-06, `FUN_088c0ba0` / `FUN_088c0ed0` / `FUN_088c1328`, read from the machine code): `bf_dlg_w` nine-slice centred, sized to the text (`ui_dialog_size`), Yes / No buttons `bf_dlgb0` / `bf_dlgb1` at a third and two thirds across, the chosen one on its lit picture (`bf_dlgl0` / `bf_dlgl1`) at the pulse; no dark overlay. Every Yes/No question in the port uses it. Its open animation isn't ported |
| Phase 7 player name | `FUN_088d497c` / `FUN_088d5a70` (sceUtility OSK) | A new Battle Mode game (after phase 9's Yes, or straight away once Story Mode is completed): the keyboard titled "Input Player name" (`0x08be78d0`) on "Player" (`0x08be78c8`), up to 12 characters. OK keeps the name and opens Battle Mode; the new game's Battle Mode block gets it (`startup.c` after `savedata_battle_mode_new`, the game's strcpy into `+0x860F0`). Cancel goes back to the mode menu | The keyboard is the port's stand-in (see "On-screen keyboard"); the game's phase 7 background isn't drawn (the title stays) |
| Battle Mode top menu | `CBattleModeMngr::Initialize` `FUN_08838aa0`, help `FUN_088387a4` | Items from `0x08c76be0` (1-5), buttons `bf_scmb2-6` / `bf_scml2-6` (parts 0x87 + id, 0x8D + id), text id + 4 and help cursor + 0x10 from the table at `0x08c7a6b0`. The menu is a `CTopMenuWndRoot` (Create `FUN_08ad9150`, buttons `FUN_08898b84`, draw `FUN_08899078`) at (-8, 48), buttons 0x1B apart, text (0, 7, 14, 14) at (+0x20, +4); the selected button's top-left 0x9C x 0x19 is stretched over 0.1 s to 2 px taller each way and 156/25 x 4 px wider from (x - 2), with the cursor picture over it and the 16 px text at (+0x22, +3) at the cursor's pulse. The Story Mode hub's menu is the same (`FUN_08894664`). The picture of the item under the cursor (`bf_ttl(id+1)_pic`, `FUN_08a609e8`) is at (0x1D6 - 0x120, 10) (`FUN_08a604e8`) | Battle opens its flow. System Menu opens `CSystemMngr`'s menu (see "System Menu" below). OKE Configuration, Team Formation and Shop open their screens (below). The picture rises in when the menu comes on top and when the item changes (`FUN_08a60530`): over 0.25 s it starts (1 - 0.9) x its height lower and alpha 0.2, eased as `start + (end - start)(1 + e^-k - e^(-k t / 0.25))`, k = 8 for the height (`FUN_08a6070c`), 4 for the alpha (`FUN_08805254`); ported 2026-12-13. The 3D scene behind the menus isn't drawn (`bf_back` instead). Cross: the top menu's code (`FUN_08838604`, `CTopMenuWndRoot`) reads only circle, so the game seems to ignore cross there; the port goes back to the title on cross (not checked against PPSSPP) |
| Story Mode's briefing hub | `CBriefingMngr` `FUN_088926d0` / `FUN_08892c1c`, menu `FUN_08894664` | The same screens with the hub's six items (Lesson first) and Mission under Battle; see docs/story.md, "The briefing hub and mission battles" | See docs/story.md |
| Story Mode's Lesson card screen | `CLectureMngr` Initialize `FUN_08936d50`, input `FUN_0893834c`, draw `FUN_08938d80`; cards `CLectureCredit` (`0x08c80f00`), `CLectureCard::Draw` `FUN_08933a90` | The listed lesson cards two to a row on the right (`lc_wnd_b` / `lc_wnd_l`, title, lesson icon and its done / not done label), the cursor `lc_cur`, the rows sliding, help 0x18, Stop Lesson (square) while a lesson is taken, the start / start over / stop questions; a card's first script plays on the screen. See docs/story.md, "Lessons" | The cards' 3D drum is drawn flat (the five near rows); the question box is the port's |
| Story Mode's hidden scripts on the screens | `CEventScriptField` Seek in each screen's start (`FUN_08ac27cc` and the screens' own, menus 0x1E-0x5A) | Played over the screen as it opens: System Menu, Battle, Test Program, Battle Arena, Mission, Shop, OKE Configuration and its card select, hardware lists, software, chip settings (by chip id), customize, emblems and notes, Team Formation's top menu, team cards and members | The replay camera and the sample programs (screens the port doesn't reach) |
| Battle (select) | `CBattleSelectMngr::setupTopMenu` `FUN_088838f8`, help `FUN_088832a0` | Test Program, Battle Arena, Matchmaking (Mission is left out in game mode 2; Story Mode has it), strings from `0x08c79410`. **Right side (2026-12-05, from the owner's PPSSPP shot and `FUN_0888206c`):** `CVictoryPointWnd` (`FUN_0885e0c4` / `FUN_0885e1d8`, draw `FUN_0885e358`): the stripe window of parts 0xCA-0xCE, 0xAA x 0x1E at (0x1E0 - 0xAA, 2), "Victory Points" (CBattleModeMngr string 0x28, font 0, 6, 12 x 12, colour 8) at (+10, +9), the points (`+0x48394`) in 5 number cells with unit P at (+0x60, +9). The record window (`FUN_0882177c`, Create `FUN_088218fc` at (0x126, 0x22), draw `FUN_08821a50`) reads the battle records at `+0x481F0`: Battle Mode shows "Test Programs Run:" (`bf_inf0`, string 8 at (+0x1F, +6), the count right-aligned on +0xA0, `FUN_08821e6c`), the Battle Arena record (`bf_mdl_inf0`, string 9 at (+0x1F, +3), then a medal `mdl_gld` / `mdl_slv` / `mdl_brz` and its count for each kind won, `FUN_08821ff4`, `FUN_08822178`..`FUN_08822808`) and "Number of Battles:" (string 7); Story Mode shows the rows of the hub items on its menu (Mission: "Completed Missions:", string 10). Text styles `FUN_08822960` (blue 0xFFB2916B). After a battle the test, arena and mission flows add one to their record (`FUN_088234f8`, `FUN_08808f98`, `FUN_08818ff0`). The picture the port used to show there was its own | Matchmaking (`CMatchMakeFlow`, an offline tournament / league organiser, not network play) opens its screens: see `docs/matchmaking.md`. Not ported: the arena's medal result and Victory Points award after a win (the rest of `FUN_08808f98`), so the arena record and the points change only through saves made by the game |
| Test Program | `CBattleTestMngr` `FUN_08827c98`, `setupTopMenu` `FUN_08828db8` | Six items, text id + 3 and help id + 0x39 from `CBattleTestString` (`0x08c6ad50`); Start Test checks for an enemy and a friend (strings 84, 85) and asks "Start battle?" (33, Yes 31 / No 32). **Right side and map panel (2026-12-05, from the owner's PPSSPP shot):** `CBattleInfoWnd` (`FUN_08830024`, Create `FUN_088301dc`, draw `FUN_08830e0c`, mode 0, places from the tables at `0x08bcf514`): the Enemy and Friend cards, `CTeamDataWnd` type 8 (`FUN_08acacb8`: `bm_can00` in frame 1 for the Enemy and 0 for the Friend, header `bm_enemy` 0x2EF / `bm_friend` 0x2EE as a 0x60 x 0xD rect at (0x24, 2), the formation grid with the marks, "1 2 3" with the names, the pictures) at (205, 12) and (205, 130); VS (part 0x3E) at (324, 108); "Test time" (`0x08c6b038`, dark 6 / 12 x 12) at (362, 108) and the time in part 0x54's digits with unit picture 0xB of part 0x55 (`FUN_08831168`, both in 0xFF404040); `CStageInfoWnd` mode 0 at (2, 146) (`FUN_08aa8d00` size, `FUN_08aa97d4` frame of parts 0x2E7-0x2EC, `FUN_08aa8f2c` draw, `FUN_08aa887c` values): the stage picture, Map with the size in metres, Air Temp. (the stage's word at `0x08c39140 + 0x10 n`, "---" for random) and Barricade (Off / Normal / Damage). The settings are the save's: `CBattleParam` at `+0x40C40` (size +4 and time +8 as floats, barricade +0x10; a new game has 540 m, 120 s, Normal, `FUN_0889c51c`) and the stage at `+0x41300` (25 for a new game; `normalizeDataBase` `FUN_08824084` turns a stage that can't be chosen into 2). The top menu shows no values | Test Time opens its number window (2026-12-31, see "Number windows" below). Type 9 cards (when `FUN_0889ede4` is set) are drawn as type 8. The port's own: saves it wrote before these were kept have zeros there, which it repairs to the new game's values on entering the Test Program |
| Damage Settings / Conditions (2026-12-07) | `CDamageSettingWnd` (`+0xA0`: Create `FUN_088b53d4`, update `FUN_088b56a4`, draw `FUN_088b59cc`; mode 0xF begin `FUN_088250cc`, update `FUN_08826468`), the Conditions popup (`CPopupMenu +0xA4`, Create in `FUN_08827c98`, mode 0x10 begin `FUN_0882a5b8`, update `FUN_08826554`) | Damage Settings opens a 0xA2 x 0x47 window at (0x8C, title + 0x3B) (beside its menu item) with Knock Down, Weapon Dam., Armor Dam., Obst. Dam. (CBattleTestString 0x15-0x18) each On / Off (0x19 / 0x1A), the switch's place lit 0xFF98A88A; up / down (a fresh press wraps), left / right switch, circle keeps all four in `CBattleParam +0x18` (`FUN_0887e23c`), cross drops them; help 0x47 + row. Conditions opens a 4-row popup at (0x8C, title + 0x4E), 0x9E wide, strings 0x1B-0x1E, help 0x4B + row, on the current condition (marked); circle sets `CBattleParam +0` (`FUN_0887e1f4`). The window's drawing is shared with Matchmaking's (`src/game/damage_wnd.c`). What they do in battle: `docs/battle.md`, "Damage Settings" | The cursor box colour 0xFF3F3F3F was measured in a PPSSPP shot of Matchmaking's copy of the window (the CCursorWnd's colour 8); its alpha breathes 1 -> 0.7 -> 1 every 0.6 s from the open (`FUN_088b53a4` starts it, `FUN_088b4e84` draws it; ported 2026-12-13); the cursor box slides between rows over 1/12 s (`FUN_088b3f40`, time `+0x158` from `FUN_088b3c6c`; ported 2026-12-13 with the game's usual time-value ease, k = 4, assumed for this box). Port: the mouse picks a row and clicks On / Off |
| Select OKE to Test | the popup `CPopupMenu` (`+0x78`, Create `FUN_08a6fce8` in `FUN_08827c98`, opened by `FUN_08824970`), then `beginModeMember` `FUN_08829970` with Team Formation's member window (`CTeamMemberCardListWnd` `FUN_08ac86f0` / `FUN_08ac7f5c`), the card `CTeamDataWnd` type 10 at (0xCD, 0xC) | **2026-12-05:** Select OKE to Test opens the Enemy / Friend popup (x 0x8C, 0x50 wide, part 0x9B with borders 12 / 4 / 6 / 6, rows 14 + 1, strings 9 / 10, help 0x3F / 0x40). Choosing one opens Register Member on that battle team (`CCarnageHeart + 0x40C80`, kept in the save), sharing Team Formation's code (`src/game/team_members.c`): the three slots with First / Second / Third OKE, the team's card and the formation window, the key guide (CBattleTestString 0x2F / 0x30: square Unregister, triangle + d-pad Formation, up / down Change Team), help 0x41 / 0x43 / 0x42, "Unregister OKE?" 0x25, a blank card gives 0x2C. The card grid lists the 32 saved cards, then the two simulation OKEs (cards 32 + 6 and 32 + 7, `preset/oke_t01_1.bin` / `_2.bin`, loaded by `CCarnageHeart::Reinitialize` `FUN_0889f260`), numbered 33 and 34 as the PPSSPP shot shows. A new member takes the first free spot (`FUN_08ac8eec`) | The popup's cursor row is a grey bar with white text, matched to the PPSSPP shot (the list cursor's own drawing isn't traced); its y is the title height 0x18 (`FUN_0895ef4c`) + 2. Type 10 is drawn as type 8. The team rule check (`FUN_08891fc8`) is ported (2026-12-11, [team-rules.md](team-rules.md)). Cross on the slots goes back to the Test Program menu |
| Map | `setupFieldMenu` `FUN_088291cc`, `CStageInfoWnd` mode 1 `FUN_08aa8f2c`, `CStageSelectWnd`, `CPopupMenu` `FUN_08a6fce8` | The Map menu shows the stage window at (210, 80): "FIELD%02d" (order table `0x08c3902c`, `FUN_08aae854`) and the name on part 0x2ED, then the picture and Map / Air Temp. / Barricade ("RANDOM" and stage 0x19 for a random stage). Map Size and Barricade open popups at (0x8C, title + 0x15 / + 0x28), widths 0x50 / 0x9E, strings 14-16 / 17-19, help 0x45 / 0x46. Barricade Off opens the off-map seconds window under the popup (2026-12-31, see "Number windows" below). Select Map (at (0, 0x50)) is a row of the stage pictures (`0x08c38fc4`) in the order table, "RANDOM" at place 0, from x (0x1D0 - 3 w) / 2, w + 8 apart, the name window `bf_mpwind` at y 164 with the name centred, key guide string 54 ("Select Randomly", triangle); the default stage is 2 (`FUN_08824084`), the default size 540 m. Only the stages the save has (map state 1, never 13, `FUN_0889ed84`; the Shop's map items add more) are in the row: the list relayout `FUN_08aaf7a4` places only switched-on entries, so a map not bought yet is left out. The row shows one picture before the scroll place (cut by the screen edge) and one after the three; the cursor window's arrows (`FUN_08ab0be0`) show at its left edge when there is an entry before it and its right edge when there is one after (+0x48 / +0x4C, `FUN_08aafae4`); a held left / right stops at the ends, a fresh press goes round (`FUN_08ab00d0`) | One stage instead of the game's several (`+0x6c4` flags); size and barricade are kept and used in the battle. The cursor jumps instead of easing over 1/6 s, and the cursor frame (part 0x5A, fading) isn't drawn. The pictures' shadow and the name's 8 x 16 text are matched to PPSSPP, not found in the code |
| Mission (Story Mode) | `CBattleMissionMngr` Initialize `FUN_0881d210`, modes `FUN_0881cb44` / `FUN_0881a9c4` | **(2026-12-07, from the game's code)** Title "Mission" (CBattleMissionString 2). Menu (+0x4C, as Battle's) "Select Team" / "Start Mission" (ids at `0x08bfe438`, text id + 3, help id + 0x2D), shown by menu words 0x35 + 0xD / 0xE. The mission team's card (+0x50, type 2 lit at (0xCC, 3)): the save's word +0x40C04 (`FUN_0889ce20`), set by Select Team (`FUN_088847f8`) and by the lessons' op 0x2C (to 0); with Select Team hidden (lessons) Start Mission uses it. `CMissionInfoWnd` (+0x58, base class `FUN_08962300`, x 0xF4, bottom 0xE3, 0xED wide): "MISSION%02d" (mission word + 1), the name, Conditions, Enemy Info (the enemy designs' body kinds with x1..x3) and Map. `CMissionRegulationWnd` (+0x54, `FUN_089630b8`, x 7, bottom 0xE3): banned / available OKEs, weapons, CPUs, chips and Manual, at most 9 rows, only when a rule lists something (lessons). The stage's pictures (+0x5C, `ms_N_1..3`, parts 0xF4 + 3 x (stage - 26)) as a slide show at (4, 0x48). The script hidden on Mission (menu 0x34) plays over it. Select Team opens the team cards (title "Select Team"; card, rules and info hidden) and comes back; Start Mission asks "Start mission?" (0x27), Yes starts the battle; cross goes back to Battle | **Team rule checks (2026-12-13):** the mission's rule set is built from its record as `FUN_08886d0c` does (OKE kinds, weapons, CPUs, chips 1-0x35 with 0x35 always allowed, programs always and Manual by +0x3B8, the team's OKEs by +0x2BC) and the mission team is checked with `CBreachRegulation` (`team_rules.c`, `FUN_0881bb74`). Start Mission (`FUN_0881c25c`) is greyed with help 0x2F ("You don't have a team selected.", 0x30 in the early lessons where the hub's item 2 isn't open) when there's no usable team, and greyed with the card's breach text (`FUN_08b7c75c`: 0x1C-0x26 with the member's number and the kind / weapon / CPU / chip / setup name) on the help line when the team breaks a rule; those lines are red (`FUN_088ffe94`); circle on a greyed Start Mission only beeps (`FUN_0881b328`). Checked in the cloud with a temporary hack giving mission 39 record 18's rules (one OKE kind allowed): greyed, red "OKE 1 is a Agrios type OKE" line; the real missions with rules are lessons, not reached in the cloud. **No slide-ins:** the windows only show (`FUN_0881da8c`); the menu's open (`FUN_08ad6f98`) is the one animation and is ported. The lessons' guide arrow and the title bands' "go back" mark are drawn (`lesson_guide.c`, see story.md, "Lesson guide marks"). Not ported: the help's 0x31 branches (network / mode 9) aren't reached offline; not compared with PPSSPP yet |
| Battle Arena | `CBattleArenaMngr` `FUN_0880a310` / `setupTopMenu` `FUN_0880d424` | Select Opponent, Select Team, Start Battle Arena, strings from `0x08c69338`; the 100 opponents (names `0x08c518f0`, records of 0x3C0 bytes at `0x08c51c10`, read as `FUN_08807dbc` does): stage (`+0`), OKE count (`+4`), OKE files (`+0x14`, 0x40 each, `GetEnemyOke` `FUN_08886384`), their formation spots (`+0xD4`, a word each), time limit (`+0x114`, → `CBattleParam +8`); "Start Battle Arena?" (36). Select Team lists the 16 team cards: a team must be the player's (status 1; others give team string 0x1F, an unused one "Invalid team.", 37) and have an OKE (team string 0x49); Start without a team gives string 48. The whole team fights the opponent's whole team, each OKE on its spot  **Screens (2026-12-05, from the owner's PPSSPP shots):** the top menu shows the chosen team's card (`+0x58`, type 2, lit, at (0xCC, 3); an empty card with no number before a team is chosen) and the opponent's info window (`+0x60`, vtable `0x08ca01d8`: create `FUN_08b7bd10`, draw `FUN_08b7bec0` / `FUN_08b7c054`; x 0xF4, bottom 0xE3, w 0xED): title "BATTLE ARENA B%02d" (S%02d in Story Mode, `0x08c69318`), the name, Conditions / Enemy Info (OKE name and x1..x3) / Map (CBattleMissionString `0x08c6ac28`, 0xF..0x1A) and Victory Points (record `+0x3B8` x (3 - medal) / 3, unit `0x08c69320`), with the medal (parts 0xF0/0xEF/0xEE) at (x+200, y-2). Behind it the opponent's pictures (file set `battlearena_bNN`, `bar_NN_1..3`, 268 x 152) play as a slideshow at (4, 0x48), 0x10C x 0x98: 3 s each, 1 s cross-fade. Select Opponent (mode 3, `FUN_0880df40`, `FUN_0880f374`) lists ids 50..99 in Battle Mode (0..49 in Story Mode) in a frame of part 0x9B at (2, 0x18), 0xB4 x 0xCD, 12 rows 16 px apart, medals 0xF3/0xF2/0xF1, a scroll bar; the help line is the opponent's own text (`0x08c51a80`); the info window grows to 0xD0 with Match Time and the stage window (no frame) at (+5, +0x78). Circle chooses, cross goes back without changing. Select Team (mode 4, `FUN_0880e214`) is Team Formation's card list (`FUN_08acfde8`, now `team_card_list_draw`) with help string 46 | Story Mode's unlock filter (`FUN_08807ce8` against `0x08bc91b8`) isn't applied, so all 50 show; the rules (banned parts, the team size limit of string 28, the opponent's own victory condition) aren't checked; the rules window (`+0x5C`, held with square), the list's slide-in, and the 3D background aren't ported; the cursor bar is the CCursorWnd's colour 8 (0x3F3F3F) breathing (alpha 1 -> 0.7 -> 1 every 0.6 s, `FUN_088b4e84` / `FUN_0888f870`, started when the list opens, `FUN_0880eb90`; ported 2026-12-13); the 0x6D6D6D measured on the shot fits colour 8 at alpha about 0.75 |
| OKE Configuration | `CDesignFlow` `FUN_088b94f0`, `CDesignMngr` (see below) | See below | See below |
| Team Formation | `CTeamFormationFlow` `FUN_08ac01b8`, `CTeamFormationMngr` (see below) | See below | See below |
| Shop | `CShopFlow` `FUN_08a71dc8`, `CShopMngr` (see below) | See below | See below |
| Battle | `CBattleTestFlow::buildBattle` `FUN_08823774`, `CBattleArenaFlow::CImpl::buildBattle` `FUN_088098e0` | The battle starts with the chosen OKEs on the chosen stage's map (`CPresetStage` entries at `0x08c21854` (0x14 bytes each), field 0 = `land/mapNN`) and time limit. After it, circle returns to the screen it was started from | See `docs/battle.md` |

### Title bands

`src/game/menu_title.c`, hand-written from `CMenuTitleWnd` (Initialize `FUN_0895f348`,
Push `FUN_0895ef54`, Pop `FUN_0895f104`, Clear `FUN_0895f188`, update `FUN_0895f74c`,
draw `FUN_089610ac`). The game keeps a **stack** of up to 6 titles, each with a colour
that picks its band picture `parts/bf/bf_ttl<colour>.gim` (0 root, 1 lecture, 2 OKE
design, 3 team, 4 battle, 5 shop, 6 lounge, 7 root again: the trophy band). The newest
band is at (-30, 0) with its text at (+0x36, +3) in a 16 x 16 white style; each older
band peeks out 14 px further right and 3 px higher, drawn first. A push drops the new
band in from y -24 (after the older ones slide 14 / 3 if there are any), a pop lifts the
top band to -24 after 3 frames and the rest close up; each move is a 0.1 s exponential
ease. Pushing the title already on top (same text and colour) does nothing.

What pushes what (checked in the export; screenshots of PPSSPP show 3 bands on
Hardware and 4 on Weapon 1 and Edit Chips):

| Where | Titles (colour) |
|---|---|
| Battle Mode top menu | clear, "Battle Mode" (7) (`FUN_08838468`) |
| Story Mode hub | clear, "Story Mode" (0) (`FUN_08892c1c`, `FUN_08894c60`) |
| Battle, Test Program, Battle Arena | pushMenuTitle (4): the menu's own title; already in the stack pops back to it (`FUN_08826ad0`, `FUN_08883d90`) |
| System Menu | "System" (6) (`CSystemMngr` `FUN_08abaa14`) |
| OKE Configuration | "OKE Configuration" (2) (`FUN_088be348`); Select OKE Card (design string 0x18, `FUN_089e76a8`); OKE Customization, Emblems, Notes: the top menu item's text; "Hardware" (`FUN_088f6748`) then the category's text (Weapon 1, Energy...) |
| Software Setup | `CSoftDesignMngr`'s pushMenuTitle (`FUN_08a8a11c`, colour 2) per mode (switch at `FUN_08a7a3c4`'s caller): "Software Setup", "Edit Chips", "Select Area", "Move" / "Copy", "Paste Macro", "Move Start Location", "From Another OKE Card", and in a chip's settings the chip's title (`FUN_08a8a284`: the short name table `0x08c851d8`, else the chip name; none for Return) |
| Team Formation | "Team Formation" (3) and on it Emblems, Transfer Team Data, From Save Data |
| Shop | "Shop" (5) (`FUN_08a73798`), then the category (`FUN_08a74510`) |

Port: each screen builds its list of titles every frame (`battle_menu_titles`,
`soft_titles`, the screens' `draw_title`) and `menu_title_draw` animates the shown stack
towards it one push or pop at a time, as the game's update does towards its master stack.
`chexa-menu-title-test` checks the places and the moves. The lesson guide's mark beside the
newest band (+0x57C: the circle button at (x + 0xDC, y + 0xD) and `bf_u_arr0`'s U-turn at
(x + 0xF0, y + 2) bobbing down from 10 px every 0.4 s) shows when a lesson's item isn't on the
screen (`menu_title_guide`, `lesson_guide.c`, 2026-12-13; the battle menu's isn't drawn). Not
ported: the Lesson screen's
"Lesson" band (colour 1); Team Formation's other titles (Select Team, Select OKE Card,
Register Member, Wireless Connection) aren't matched to its modes yet.

### OKE Configuration

`src/game/oke_menu.c` (the screens) and `src/game/oke_parts.c` (the hardware rules),
from `CDesignFlow` (`FUN_088b94f0`: the top menu's item starts a sub-flow, 0 the card
select, 1 `CHardDesignFlow` `FUN_088f26c4`, 2 `CSoftDesignFlow` `FUN_08a7868c`) and
`CDesignMngr` (constructor `FUN_088bd918`). Text is `CDesignString` (`0x08c7a868`) and,
for the hardware, `CHardString` (`FUN_088ffb4c`, `0x08c7ee48`, 0xFF strings); part
names are `CEquipmentName`'s and `COkeName`'s tables. Everything is read from your EBOOT.
The card worked on is `CGameCommonDataBase`'s current OKE index (`FUN_0889cd3c` /
`FUN_0889cdd0`, shared block `+0x40C00`), so it is saved with the Battle Data. Changes
go into the save's card at once: a battle copies the card when it starts, and System
Menu writes it to the file.

| Screen | Game | Real | Stand-in |
|---|---|---|---|
| Top menu | `setupTopMenu` `FUN_088b9c28` | Items from `DAT_08bfe348` (0-8), text id + 0x18, help id + 0x23, on `bf_menb2` / `bf_menl2` / `bf_new00` (parts 8, 9, 0x85). Battle Mode's menu limits (`FUN_0895de04` on entry, read by `FUN_0895e3c4`) leave out Snapshot. On an installed card (status 2/3, `FUN_089eea58`) all but Notes are disabled (string 0x6F). Software and the rest need a design first (string 0x2E) | The title bands are in "Title bands" above (colour 2, `bf_ttl2`, the blue band with the gear, in lessons too). The menu's place is the port's (as Team Formation's); Snapshot is in "Snapshot" below |
| The card window | `COkeCard` (`src/game/oke_card.c`): `Initialize` `FUN_089e5dcc`, `Draw` `FUN_089e4b50` = `drawWeightLine` `FUN_089e4cf0` + `drawType` `FUN_089e4f48` + `drawHardware` `FUN_089e6324`; on OKE Configuration's screens a `COkeCardNumber` (`FUN_089e69f4` / `FUN_089e6a28`) placed by `CDesignMngr`'s draw (`FUN_088bce14`) | The card itself: the weight band `oc_wbg0-3` by the weight state (`FUN_089edf40`; `oc_wbg1` empty, `oc_wbg4` selected) with the program mark at `+0x76` (CHardString 0xFE "Manual" when a program holds Button Input, Button Assignment, Analog or an Input Counter on 0x26-0x28, `FUN_089ee26c` / `FUN_089f85b0`; else 0xFD "Auto" when the programs hold any chip, `FUN_089e4608`; else nothing), the name band `oc_stbg0/1` with the card's name or its body's (`FUN_089eebc0`), the hardware band `oc_hdbg` with the OKE's picture (`CreatePicture` `FUN_089e431c`: 48 x 48 index8 at hardware `+0x2B0`, 256 colours at `+0xBB0`; how the picture is taken: see "The OKE card's picture" below), the emblem (`FUN_089e447c`: 32 x 32 index4 at `+0`, 16 colours at `+0x200`), `oc_bso_0`, and `CEquipmentIcon` (`FUN_088d88a4`) cells of `bf_icon0`: weapons (icon by ability and category, `FUN_088d8770`), armour, additional armour, options. On OKE Configuration the current card alone at (0x140, 0x6C), its number (card + 1) at (+3, +3); the lessons' highlight rectangles fit it (Software Setup's "Auto indicator" is (433, 104, 48, 26), the whole card (318, 106, 162, 91)) | The number's digits are text, not the game's number picture (`FUN_088c4814`); the slide the card comes in with (`+0x7130`), the privacy key (`oc_key`) and the "new" mark aren't drawn; the mark's colour on a selected card (colour 10) and the half-dark squares behind the pictures (colour 1, alpha 0x7F) are guesses. The port used to show a bigger window with the stats; the game has none |
| The OKE beside the menus | the design viewer `DAT_08c7a860` (draw `FUN_088fb530`, opened in mode 1 by `FUN_088bcfb4` / `FUN_088fad64`, framed by `FUN_088fde78` mode 2 from `FUN_088fb12c`); `src/game/oke_view.c` | The current card's model (the card under the cursor in the card list). The view is mode 1's: x 0x14, y -0x14, 0x1E0 x 0x110 (`FUN_088fb530`; mode 2's 0x5A / 0x186 is for the other modes), CCamera's 30-degree field (`FUN_08b08708`, aspect from the view `FUN_08b08804`, near 1, far 1000); looking at the middle of the body's height from the body's distance in `0x08c7ebb0` (23.6; 22, 27, 26.1, 37.6, 25.6 for bodies 10, 12, 13, 14, 32), -0.25 rad and 0.45 rad. **Rotate camera:** the analog stick turns the view every frame the model is shown (`FUN_088fd20c` mode 1): (stick - 0x80) x 0.0006 rad a frame (`+0x1ab60`), x round (`+0x18bf8`, wraps at +-pi), y up and down (`+0x18bf4`), kept in -1.0208 .. pi/2, also after adding the -0.25 (`FUN_088fd7f0`). Lesson 3's script (`adv/tutorial_a.chs`) tells the player so. **Paint:** the paint file (`battle/<body>/paint<n>.gmo`) holds its textures, then a palette-only twin of each with the same name: frame 0 the colours as drawn, frame 1 (22 of the Agrios' 133) a mask, 0x0000FF a main-colour entry, 0xFF0000 an accent one. `COkeObject::UpdatePaintColor` (`FUN_08a6c3f0`) rebuilds each marked entry from the card's main / accent colour (hardware `+0x248` / `+0x24C`, each channel x2 + 0x1B, `FUN_08859da8`) times the source entry's brightness x 1.5 x 255 / the brightest marked entry. Unpainted, the marked entries are the files' red. **Emblem:** the paint's `EMBLEM01` image takes the card's emblem (hardware +0 pixels, +0x200 palette) and, of the materials drawn with it, slot i shows only when bit i of `+0x254` is set (`FUN_08a6b288`, `FUN_08a6b050`, `FUN_08a6b33c` / `FUN_08a6b464` with the body table at `0x08c2b65e`: the Agrios' slots are materials 0, 1, 2). Unset, the placeholder emblem (a black triangle) showed on the chest. **Weapons on the mounts (2026-12-05):** each body file's `WEAPON2` lines name the bone of weapon slots 1-5 (first number, COkeFile `+0x7F0`, copied to COkeObject `+0x5A4` by `FUN_0885a470`). The model has up to 50 weapon shapes, parts `part-WA01` .. `part-WE10` (names at `0x08c8a038`, matched ignoring case, `FUN_08a6a1f4` / `FUN_08b0993c`). `FUN_0885a8bc` puts each slot's weapon on: the table at `0x08bd2fe0` (signed bytes, body x 0xDC + weapon type x 10 + slot x 2: mount row, shape column) picks the shape for the weapon's type (`FUN_08855f54`), and the slot's bone draws that part (`FUN_08a6af0c` → `FUN_08a6ac8c`); an empty slot (0x3C), a slot with no bone or a shape the model lacks changes nothing. When a body is set up the file's `!EQUIPMENT` default weapons go on (`FUN_0885b794`); the design viewer then puts the card's on whenever a weapon is fitted (`FUN_088f45c4` sets the flag, `FUN_0885c184` applies it). The port applies the card's weapons every frame, which gives the same picture. E.g. Sem: Nobelium Shell (assault gun) WA01, Gallium Beam Gun WA02, 215 mm Shell (cannon) WA07, checked against the owner's PPSSPP shots. Battle sets up its OKEs through `FUN_0885bfd0`, which first calls `FUN_0885b938`: that overwrites the body file's weapon list with the card's, so `FUN_0885b794` puts the card's weapons on and a battle OKE never shows the file's defaults (corrected 2026-12-19; an earlier reading missed `FUN_0885b938`). Not drawn under Software Setup and Emblems (the emblem editor has its own close-up); Notes' panel lets it show through | Which side 0.45 rad turns to and which way the pitch tilts: the decoded rotations (`FUN_08b53394` / `FUN_08b53338`, VFPU `vrot`) are the usual ones, but Ghidra drops the VFPU code that applies them, and the close-up presets (`0x08c7d770`, e.g. the Agrios' arm at x 2.8 seen from yaw -1.6) fit the opposite yaw sign; the port keeps eye = look-at + d (cos p sin y, -sin p, cos p cos y). The bounding box's middle is the hit boxes' (`oke_body_height` / 2), not `+0xb164`. The specular colour (`+0x250`, tables `0x08bd6d10` / `0x08bd6d24`), the lighting and the hangar round the model, and the part screens' close-ups aren't ported (the emblem editor's are, see Emblems). The guide at the bottom left is CDesignString 0x8A (rotate with the stick, move, zoom in / out on L / R, change background, reset), set by `FUN_088be640`: a separate view mode of CDesignMngr (mode 8) that puts the viewer in mode 3 (whole screen, the close-up preset at half its distance) with its own controls (`FUN_088bf2f8`: L / R zoom +-0.2 on `+0x18c08`, the d-pad moves `+0x18bfc..`). That is the top menu's Snapshot (confirmed 2026-12-05 from `FUN_088be640`, see "Snapshot"). The top menu's own key guide (+0x58 with 0x88 "Rotate Camera", shown by `FUN_088be348`) isn't drawn by the port: not checked against PPSSPP |
| Select OKE Card | `FUN_089e6ba8`, `COkeCardSelectMngr` | The 32 cards; circle makes the card current ("Currently editing OKE Card." 0x124 / "This OKE Card is blank." 0x125), installed cards refused (0x6F). Square asks "Delete this design?" (0x66) and clears the card (`FUN_089eea80`), triangle copies: choose where (0x65), "Copy OKE Card here?" (0x67 / 0x68 over a used card) | **Layout (2026-12-05, from the owner's PPSSPP shot and `FUN_089eaa08` / `FUN_089ebc94`):** two columns of card windows (`OkeCardGrid` in `src/game/oke_card.c`), each with its 2-digit number picture (`COkeCardNumber`, leading zero, white set) at (+3, +3); the cursor part 0xB6 at (0x91 + 0xA0 col, 0x30 + 0x58 row), 0x9E x 0x57; two rows shown, the scroll bar (part 0x42) at (0x1E0 - w, 2), 0xE0 tall, counted in rows; the key guide at (1, 0xCE) on part 0xE0: message 0x23 "Delete / Copy" (0x24 "Delete", 0x22 none on an installed card), 0x26 "Paste" while copying; help message 0x1D, 0x1E while copying (table `0x08c7a6b0`, `FUN_088af824`). No OKE model behind it. A deleted card also leaves the teams it was on (the port's choice). **Not as the game:** the game turns the cards on a 3D carousel, the port lays them flat; the stacked card edges at the bottom left and the "new" / key marks aren't drawn |
| Hardware | `CHardDesignMngr` modes 1 (`FUN_088f6748` / `FUN_088f7b00`), menu `FUN_088f9694` | Body, CPU, Armor Thickness, Additional Armor, Weapon 1-5 (as many as the body's `+0x18`), Energy, Engine Output, Option 1-4 (the body's `+0x14`); text `CHardString` 0xCF + item, help 2 / 3 / 0xF3 / 0xF4 / 4 / 0xED / 0xEE / 6. On a blank card only Body can be chosen (`FUN_08ad8944`; 0xF6 for the rest). **Layout (the game's):** `CTopMenuWndEx` (`FUN_08ad7cd4`, built in `FUN_088f9694`) holds two `CTopMenuWnd` pages at (0, 0x1C) on `bf_menb2` / `bf_menl2`, buttons 19 px apart: page 1 Body, CPU, Armor, Add. Armor and the weapons, page 2 Energy, Output and the options. **Right or left** turns to the other page (`FUN_08ad8ad4`; the cursor keeps its row or goes to the new page's last), and while the menu takes input part 0x86 draws an arrow at (0x88, 0x25) pointing right on page 1, at (0x8C, 0x25) pointing left on page 2 (`FUN_08ad8cd4`). No card window. The weight window at (0x124, 2) as on the parts lists (`FUN_088f51f0`). The info window (class at `0x08c99fa8`: `FUN_089f42f8`, `FUN_089f4474`, draw `FUN_089f46b4`) is a stripe window of parts 0xCF-0xD3, 0xB4 wide, at (300, weight bottom + 3), its height by category (`FUN_089f5ab0`: 0x9A body, 0x5A CPU / Engine / options, 0x6A armour / Energy, 0x4A add. armour, 0x8A weapons); it shows the part the card holds in the category under the cursor (only on a card in use, hidden for an empty slot, `FUN_089f45c4`): the title at (+6, +10), or the part's icon there and the name at (+0x18, +10) (style 0, 7, 14, 14), rows of `CDesignString` labels at (+6, +0x22 + 16 r) and numbers (`FUN_088c4814`) at (+0xB4 x 11 / 20, same y): body 0x30-0x36 (type as text in A08160), CPU 0x37-0x39, armour 0x42-0x45, add. armour 0x46-0x47, weapons the category name then 0x3B-0x3F (power with shot count, launch and impact heat, ammo on the card, weight with that ammo), "Energy" 0x48-0x4B, "Engine" 0x4C-0x4E, options 0x4F-0x51. The button guide (`CKeyGuideWnd` at (1, 0xCE), see "Button guides" below) shows CHardString 0xC2 "Rotate Camera / Change Menu" on this menu, 0xBF "Change Menu" on a blank card, 0xC3 "Rotate Camera" in the sliders and lists. Checked on a cloud screenshot against the owner's PPSSPP shot: buttons on the same rows, arrow, weight and info windows and guide in place | The page turn is ported (2026-12-13): `FUN_08ad8ad4` puts the new page at the menu's x and opens it with `FUN_08ad6f98`, which slides it in from half the button picture's width to the left (`+0xa4`, set in `FUN_08ad62b0` from `FUN_08b57b9c`) and fades it 0 -> 1, both over 1/12 s (`0x3daaaaab`); whether the old page goes at once or fades isn't read (the port hides it at once); the first open uses the same slide (`FUN_08ad8880`); the test `FUN_088fd15c` makes before showing "Rotate Camera" isn't read (the port shows it whenever the card is in use); the info window's open is ported (2026-12-13): each time the Hardware menu is entered (`FUN_088f6748`, from OKE Configuration and back from a list or slider) `FUN_089f44e4` slides it in from half its width to the right and fades it 0 -> 1 over 1/12 s (`DAT_08bc60d8` / `dc` / `e0`), on the time-value ease |
| The parts lists | `CEquipmentSelectWnd` `FUN_088da8b8`: `FUN_088d95f8` bodies, `FUN_088d976c` CPUs, `FUN_088d98cc` / `FUN_088d9a2c` armour, `FUN_088d9b8c` weapons, `FUN_088d9df0` options | The parts the save owns (stock 2, see Shop below): a new Battle Mode game (`FUN_08918d5c`) owns everything but bodies 14 and 33, and the Shop sells the rest. The port's `--unlock-all` lists every part in every mode without changing the save (those two bodies are still on sale in the Shop). Bodies in the order at `0x08be8a80`; weapons by category, "No Weapon" when the slot may be empty, a weapon only where the body's slot table (`0x08c15c88`, `FUN_089eda88`) takes its type. The help line is the part's `CHardString` text (bodies 0xB+, CPUs 0x30+, weapons 0x4D+, options 0x8A+, armour 0x95, additional armour 0x96+). Choosing: a body takes its default loadout (`FUN_089f3a14`) and keeps paint, colours, CPU, armour and energy (`FUN_088f4df4`); a CPU resizes the program (`FUN_088f5020` → `FUN_089eeb44`: main 4 / 6 / 10 / 15 by the CPU's class at `0x08bd5f68`, sub-programs 7 for class 3; chips inside the new size kept, new ones blank as `FUN_089fcddc`); a weapon of the same category keeps its ammo up to the slot's capacity, another gets 100 rounds (types 1-8), 30 (type 9) or the slot's amount (`FUN_088da16c`, `FUN_089edb24`). On a blank card the chosen body starts a new design (status 1, CPU TP-16, a 4 x 4 program). The layout is the game's (CHardDesignMngr's Initialize; docs/DESIGN.md, "the parts list screen"): the list `bf_swnd2` at (2, 0x18) 0xA4 x 0x8D, rows of 16 px (`FUN_088da750`: `FUN_088dc490` for bodies and CPUs, `FUN_088db7a4` for the rest) with the name at (+0xB, +8), or at (+0x1E, +8) after the part's icon (`CEquipmentIcon` `FUN_088d88a4`: plate `bf_icon2` (part 0x9F) and a 16 x 16 cell of `bf_icon1` (part 7) at (+0xB, +6); weapons by ability and category (`FUN_088d8770`), armour from row 3, additional armour row 5, options row 6; none for bodies, CPUs and "none"); the cursor a solid 0x98 x 0xC bar in colour 8 (dark grey, `FUN_088b3b8c` with no picture) with its name in colour 0 (white); the part on the card marked by a 0x98 x 0xC bar in colour 10 (light grey); every other name coloured by the weight state the OKE would have with that part on (`FUN_088dad64` → `FUN_088da22c`: green under 70 % of the payload, dark grey to 100 %, orange to 130 %, red over; a new design's body list isn't weighed: bodies 0x19, 0x1A, 0x1C, 0x1D and 0x23 dark grey, the rest green). The game splits the colours with the stencil (cursor drawn with REPLACE, names outside it GEQUAL 0, inside LESS 0); the weight window (parts 0xCA-0xCE) at (0x124, 2) 0xBC x 0x1E with message 0x27, the weight with the part under the cursor (coloured by its state, `FUN_089f67a8`), "/" and the payload; the specs window (parts 0xCF-0xD3) at (-10, 0xA5) 500 x 0x3E with the part's icon at (+0x12, +4) and name at (+0x24, +5) (`FUN_088ddaac`; bodies and CPUs: no icon, name at (+0x12, +5), `FUN_088dd658`; nothing for "none") and the cells of `FUN_088dceec` .. `FUN_088dd7fc` (labels `CDesignString` 0x30-0x51; label at (+0x12 + 0x60 c, +4 + 0x1A r), number 14 px below). The lessons' highlight boxes land on them (`oke_parts` test) | The viewer window (`CEquipmentViewerWnd`, `src/game/part_view.c`) is drawn: 0x80 x 0x80 at (0x160, 0x23), sliding in from half its width to the right while its frame fades in, over 1/12 s, each time a parts list opens (`FUN_088f4bc4` → `FUN_088de768`, 2026-12-13; the fade isn't applied to the 3D model, not read), frame parts 0xD4-0xD8, the part's 3D model from `parts/hard/gmo/` (names at `0x08c7d3c0`) turning at about 1 rad a second, a body as a close-up of its OKE model (docs/DESIGN.md, "the spinning part window"); checked on the owner's screenshots: it turns clockwise from above as in PPSSPP, the body close-up's eye turns round the origin as the game's (read from the machine code; matches the owner's PPSSPP shot within about 2 px); the body's colours and the light aren't checked. The full-screen OKE stays behind, as in PPSSPP. the numbers and units are the game's number pictures (`CDrawNumeric`, `src/game/numeric.c`: digits 0xDE / 0xDF, units from `parts/bf/sd_tani0.gim`; docs/DESIGN.md, "the parts screen's number pictures"); the weapon's power is followed by a mark and its shot count when that isn't 0 (`FUN_088561ac`, read from the machine code: the weapon's count at `0x08bd5a24`, else its bullet's pieces or its missile's +4 x +8), e.g. Cluster Hammer 70x4, Particle Explosive 32x8; the five-piece windows are the top edge (9 rows), the fourth picture's light-dark stripe pair repeated, and the bottom edge (11 rows), striped like PPSSPP (which picture the game repeats is a guess); 8 rows of the list are shown, as in PPSSPP; Heat Resist is the body's heat (+0x10) x (200 - on-board %) / 100 (right at 100 %, a guess elsewhere); the scroll bar (`CCtrlScrollBarListAnim` `FUN_088b2f00` / `FUN_088b2b7c`, shown when there are more than 8 rows) is its own strip right of the list, as tall as it: part 0x42's top and bottom halves, a dark well (colour 8) inset 4 px, and a white thumb (height (h - 0xD) x rows / count, placed by the top row, pinned to the bottom once the last row shows); the colour of the "on the card" bar (colour 10) isn't checked against PPSSPP. Armor Thickness's box (312, 22, 68, 38) ("the weight turns yellow") is on the lesson's "Armor Overview" slide, not this screen. **Slides** (2026-12-13, `FUN_088db208`): the cursor bar slides between rows in 1/12 s (`FUN_088b3f40`) and a name is white where the bar covers it (the port cuts it with a scissor where the game uses the stencil); when the list scrolls a row the rows slide in from 16 px away (`+0x8B8`, 1/12 s) and the scroll bar's thumb slides to its place (`FUN_088b2a00` / `FUN_088b2a30` -> `FUN_088b2b7c` -> `FUN_088b3f40`); a wrap (fresh press at an end) places everything at once (`FUN_088b2a60` / `FUN_088b2a90`). The rows' clip area is a guess, as in the Shop; the port's mouse moves jump. Compared by eye with the owner's PPSSPP shot of Weapon 1 (Gravestone, Cluster Hammer under the cursor) using a cloud shot of a different OKE (Target Drone's shells): icon plate and place, dark cursor bar with a white name, light bar on the fitted part, state colours alike; the Cluster Hammer list itself isn't reproduced. **Ammo Amount prompt:** circle on any weapon but "None" (on a card in use) opens it instead of fitting the weapon (`FUN_088db208`, mode `+0x294` = 1): a `CNumListWnd` on `bf_swnd2` at the list's right (plus the scroll bar's width when it shows) and the cursor's row + 8, with CDesignString 0x3E "Ammo Amount", the number on `sd_wind4` in `sd_num1` digits, `bf_cnt_u` / `bf_cnt_d` arrows while it can go up / down and the unit Shl (`FUN_089e10e0`, `FUN_089e2b14`, `FUN_089e2dac`). Its `CNumSupport` (`FUN_089e306c`) starts at the slot's ammo when the new weapon has the same type (`FUN_08855f54`) as the fitted one, else at the new-weapon amount (`FUN_089edb24`: 100, 30 for type 9, or the capacity), and runs from 0 to the slot's capacity for that type (`FUN_089eda88`) in steps of 5 when the capacity is 100 or more and a multiple of 10, else 1, the ends moved onto the step grid from the start. Up adds a step, down takes one (held keys repeat and stop at the ends, a fresh press wraps; sound 0x10). While it is open the weight window and the specs window show that amount (the specs' mode 1: "Ammo Amount" and "Weight" in place of "Max Ammo" and "Max Weight", `FUN_088dca38`, `FUN_088dd7fc`). Circle fits the weapon with that ammo (`FUN_088f45c4`), cross closes the prompt. Checked on a cloud shot against the owner's PPSSPP one; the window's slide in and the arrows' exact place aren't checked; where the start chip goes when a program shrinks is the port's (kept if inside, else the corner) |
| Software | `CSoftDesignMngr` (`src/game/oke_soft.c`, the parameter sub-menus in `src/game/oke_param.c`), the rules in `src/game/pgchip_edit.c` | Software Setup: Edit Chips with every chip's parameters, Pull and Drag (square, `src/game/pgchip_deform.c`), Undo, Select Area, Save Macro and Paste Macro, Move Start Location, Change Counter Name, Copy from Card, Delete All, with the game's checks; the edited program goes back into the card. See "Software Setup" below | The number pad, flipping and turning a pasted block; the windows' frames and places. See "Software Setup" below |
| Energy and Engine Output | `CHardDesignMngr` modes 0x10 / 0x11 (`FUN_088f4018` / `FUN_088f4170`), `CTuneWnd` (`FUN_08adf134`, input `FUN_08adf454`, draw `FUN_08adf624`) | 50-150 %, left / right one step (repeating, a fresh press past an end wraps), written into the card at once (`+0x29C` / `+0x2A0`) so the weight follows; circle keeps, cross puts the opening value back. Window `bf_twnd2` at (2, `bf_ttl2`'s height) (`FUN_08adf2f4` in CHardDesignMngr's Initialize), the numbers window right under it (`FUN_08adfd8c`, y + `bf_twnd2`'s height); the hardware menu, weight and info windows stay behind | The cursor style; what is inside the two windows (sizes, gauge, rows) is the port's layout, not checked against PPSSPP |
| Name OKE | mode 9 (`FUN_088bafa8`), the keyboard through `CUtility` (`FUN_08b2552c`) | Starts from the card's name or its body's (`FUN_089eebc0`), titled "Name Input" (`0x08be31a4`); OK writes the name into the card | The keyboard is the PSP's own (system software, not in the game): `src/game/osk.c` is a stand-in, see "On-screen keyboard" |
| OKE Customization | modes 2-6 (`FUN_088ba534`), sub-menu `FUN_088b9edc` (text 0x106 + i, help 0x10A + i, each item on its menu-limit word) | Design (`CPaintWnd`, 0-3, hardware `+0x244`, "Paint Pattern"), Main / Accent Color (`CColorEditWnd` `FUN_088a1128`-`FUN_088a2aa8`: R, G, B 0-100, `+0x248` / `+0x24C` as R \| G<<8 \| B<<16; triangle a random colour, sound 0x11), Polish (`CColorLusterWnd` `FUN_088a3d40`, 0-4, `+0x250`: the scale 0xA1, the marker a red outline in the game's colour 2 drawn as eight line ends (`FUN_08ae3fbc`) sliding to level x 16 over 0.2 s (`FUN_088a3a30`, the 1 + e^-4 - e^(-4t/T) ease), "Lv" (sd_tani0 unit 5) at (0x82, 0x19) and the level + 1 in the dark number pictures at (0x91, 0x18); on the model the polish is the paint materials' specular colour, see below). Each written into the card as it changes; cross puts the opening value back. The game's parts and help strings | Checked against the owner's PPSSPP shot (2026-12-05) and now drawn as the game: the colour info window (vtable `0x08c90360`, create `FUN_088a30dc`, draw `FUN_088a3310`) at (0x1E0 - 0x7C, band + 0x39), 0x7C x 0x78, striped (parts 0xCF-0xD3), with "Paint Pattern n" (0x110 + n), "Polish Level n" (0x114 + n), "Main" / "Accent" and a `CColorSampleCell` each (part 0xAE frame, a 32 x 32 cell of its own copy of `parts/bf/cs_cell.gim` by polish level, `0x08c7a660`, palette rebuilt from the colour by `FUN_088a4528`); no card window. The Design window (`CColorDesignWnd`, 0x78 x 0x2C) and Polish (`CColorLusterWnd`, 0xAA x 0x2C) on bf_twnd2 with borders 0x12 / 0x12 / 8 / 8 (`FUN_08ae4e78`); Design's opening value boxed in colour 10, the cursor a breathing colour-8 box sliding over 1/12 s, the digits CDrawNumeric's pictures, white under the cursor (the game uses the stencil, the port a scissor). The key guide "#aRotate Camera" (design string 0x88, part 0xE0) at (1, 0xCE). The help line is the top menu item's (0x26) in every mode: `FUN_088bc9fc` sets 0x23 + the top menu's id each frame, so the sub-menu's lines 0x10A-0x10D aren't shown. Not checked: the windows' entry slides, the Main / Accent Color window against PPSSPP, whether the top menu also shows the Rotate Camera guide. Port option (off by default): Design pages on to every other body's pattern 4, kept in bits 16-23 of `+0x254` ([mod-features/all-paint-patterns.md](mod-features/all-paint-patterns.md)) |
| Emblems | mode 7, `CEmblemEditor` (`src/game/oke_emblem.c`; updates `FUN_088c6594`, draw `FUN_088d0004`) | The tool column (table `0x08be6edc`: y, button part, icon; `em_icon_00` cells, help `CHardString` 0x9E + icon), the 32 x 32 canvas at 5 px a pixel on `em_bgwnd`, the picture at its size, the palette `em_plt` (L / R pick, also on the tools), the grid (on at start, toggled). Undo (one level, a swap: `FUN_088c9630`), Pencil (circle arms it, then cross held draws: as decompiled, `FUN_088c6718`), Line / Rectangle / Oval (circle the first point, circle again draws, cross drops the point; the cursor stays where it is, `FUN_088c9cc4`; the oval shows its box), Paint (fill), Palette (the colour window with an A row, R/G/B as (b - 0x1C) / 2, A as 0-255 → 0-100, `FUN_088c96fc`), Delete Image (0xBA, Yes / No), Placement (three places, bits of `+0x254`, `em_brk_bl` / `em_brk_st`). Samples (mode 0xB `FUN_088ce050`, list built at open by `FUN_088d1984`): `EMBLEM02`-`EMBLEM75` (hard parts 0xD-0x52), then the non-blank emblems (`FUN_088cbbd4`) of the OKE cards (not installed private ones) and teams; five at a time at (0x10E + 0x26 i, 0xA7) with `sd_saro0/1` arrows and the `lc_cur` cursor, help 0xB7; choosing copies picture and palette (R, G, B kept within 0x1C-0xE4, `FUN_088c9304`). Triangle there: your own pictures (mode 0xC `FUN_088ce900`), 32 x 32 16-colour BMPs from `ms0:/PICTURE/CHE/` (the `--ms` folder), one directory entry read a frame, up to 50 (`FUN_088cc18c`, parser `FUN_088d2af8` / `FUN_088d2c80`). The port reads that folder through `src/game/emblemlib.c`: `data/emblem-library/` when no `--ms` folder is set, files in name order; and adds Save Emblem (square in either strip, port feature, `docs/mod-features/emblem-library.md`). Ranges: triangle in Pencil, a shape tool without a first point, or Paint sizes a range (mode 0xD, help 0xAA); circle opens Move / Copy / Delete (mode 0xE, table `0x08be6fd8`, help 0xAB + item); Move / Copy lift it (`FUN_088cad88`) to be moved inside the picture, flipped with triangle, turned a quarter with R / L (`FUN_088cb0e0`, re-centred by `FUN_088cb028`), pasted with circle (every pixel, `FUN_088caa40`) or taken back with cross (Undo). Square held erases. Cross writes the picture and palette back into the card (`FUN_088cb970`). The grid (`FUN_088c8380`): 33 lines each way in 0x20FFFFFF, the middle two again in 0x40FFFFFF. The OKE card's close-up (`+0x78c`, created by `FUN_088ccb10`, drawn by `FUN_088d2814`): `em_bgwnd` at (0x130, 0x1C) 0x83 square filled with the game's colour 8, the design viewer in the view (0x132, 0x1E) 0x7C square, framed by the body's close-up preset for the place `+0x88` (`0x08c7d770`, `FUN_088fde78` mode 0 at open, mode 1 easing over 1/6 s when Placement moves, `FUN_088cbba0`); the stick turns it a little (`FUN_088ca56c` from the shared controls `FUN_088c82d8`: the turn is *set* each frame from the stick, (stick - 0x80) x 100 / 128 x 0.25 / 100 rad, at most about 0.25 rad each way, and springs back to the place's preset when the stick is let go; read from the machine code). The key guide (`+0xec`, `FUN_08919ec8` at (0x2C, 0xCE) on hard part 0x68), its CHardString set each frame by the mode (`FUN_088d2554`: card 0xC0 tools, 0xBB / 0xC0 drawing, 0xBD palette, 0xC1 placement, 0xC5 / 0xC6 samples, 0xBC moving a range; the team editor 0xC4, 0xC9 / 0xCE, 0xCB, 0xC7, 0xC8, 0xCA; none elsewhere, and then the view's turn resets, `FUN_088cbe88`) | The full-screen window the game shows with the samples (`+0x4EC`) isn't drawn; the strips' scroll and the range column's slide aren't animated; the user strip shows its right arrow with fewer than five pictures, as the game's test reads. The shapes are plain Bresenham / midpoint rasterizations (the game's point list `FUN_088c8c48` isn't followed exactly); the cursor boxes; the close-up shows the card as saved (whether the game's shows edits before you leave is not checked); the close-up's easing is linear here |
| Notes | mode 10, `CCommentWnd` (`src/game/oke_notes.c`, rows `FUN_088aa304`), the tag keyboard `CKeyOskWnd` | The card's notes (`COkeDataBase + 0x1A40`: ten tags of up to 10 button marks 1-14, ten texts of up to 100 bytes, the defaults in Japanese), shown with `cm_btn_p` / `cm_wln0` / `cm_wrn0`. Tags typed on the game's keyboard (keys at `0x0047B850`, looks `0x0047B5F8`, icons `0x003F2698`, parts `cm_bf01`-`cm_wnd_p`); Move / Copy / Delete of marked cells as the game's backup and clipboard; Delete All (0x123). An installed card's notes are only viewed. **Button keyboard (2026-12-06):** opening a keyboard hides CDesignMngr's window, so no title bands (`FUN_088abb58`, shown again by `FUN_088a7968`); the list, its help (0x128) and key guide stay, under the dim (+0x178, alpha 0x80) and the keys (`FUN_088a9cc8`); the list cursor stays (steady). The keys' places were already the game's: the port's shot only looked smaller because its window was smaller than PPSSPP's. **Menus:** square's menu (+0x4A0: Paste Template File / Copy from Card / Delete All, help 0x130-0x132, `FUN_088a7f18`) and the marking menu (+0x548: Move / Copy / Delete / Save Template File, help 0x12B-0x12E) are CTopMenuWnds made at (0, 0) of the window (`FUN_088ab054`, parts 8 / 9, items 0x1D high overlapping 5): down the left under the title band, as PPSSPP shows. The menus hide the key guide (`FUN_0891a324`). Under "Delete all notes?" PPSSPP shows help 0x128 (the code would keep 0x132: PPSSPP followed). **Template files (CCommentSceneDataBase, shared block +0x45348):** 8 of 0x4B4 bytes (a notes block, then a word per note: tag taken +0x460, text taken +0x488), names 0x15 bytes at +0x25A0 ("Template File 1".. on a new game, `FUN_088a50dc`), saved words at +0x2648. The list (`CCommentSelectWnd`, Create `FUN_088a5770`: 0x8A wide, rows 0xE + 0xF high on `parts/bf/ce_wnd0` with corners 0xC; text (0, 6, 12, spacing 4) at (+0xB, +7), colour 8 saved / 9 empty (`FUN_088a6edc`); cursor a 0x3F3F3F bar 0x7F x 0xE at (+8, +6) with its text in colour 0). Paste Template File: the list at (0x8C, 0x1B) on the first saved one; an empty one plays the error sound; a saved one is laid over the notes from the cursor's row and follows the cursor (guide 0x139, help 0x129) until circle keeps it or cross goes back to the list (`FUN_088a8f80`, `FUN_088ac360`). Save Template File: the list at (0x8C, 0x54) on the first empty one, then the keyboard "Input Template File Name" (0x14 characters) on its name; OK names it, marks it saved and stores the marked cells packed from the first marked row (`FUN_088abe74`, `FUN_088a8b5c`, `FUN_088a8cdc`, `FUN_088a7178`). **Copy from Card:** +0x830 at (0x8C, 0x2D) with "From other OKE Card" / "From Save Data" (0x121 / 0x122, help 0x133 / 0x134). The card grid (+0xCD0, COkeCardSelectMngr's) takes the window's place with the help "Select an OKE Card." (0x135, `FUN_088aa07c`) and the title band 0x121 / 0x122 (`FUN_0895ef54`). Circle on this card: "Currently editing OKE Card." (0x124), on a blank one "This OKE Card is blank." (0x125), both one-button notices with the error sound; else "Copy notes?" (0x127, on No); Yes copies the card's 0x460 bytes of notes over this card's (`FUN_088ac96c`, `FUN_088a9154`). From Save Data keeps this save's 32 cards aside and puts the other save's in their place for the grid, then puts them back (`FUN_088a74b4` / `FUN_088a7658` / `FUN_088a75b0`, `FUN_088acc1c`, `FUN_088a93a8`; no "editing" check there). The rows make one panel (`FUN_088ace40`): `cm_wln0` (tags) and `cm_wrn0` (texts) cut into 10-pixel edges and a stretched middle, the pictures' top 9 rows above row 0, their bottom 12 below row 9, and each row the 0xC rows from 9 stretched to its height, in the game's colour 0; the window (0, 0x1B) moves up as it scrolls. The OKE shows through it (the design viewer still draws). The cursor (`FUN_088ab724`): the tag (3, row - 2) tw - 6 wide, the text (tw, row - 2) to 5 short of the window's right, the row + 4 high. The scroll bar (`FUN_088b28d0` at the window's right, 0xCA high, in pixels against 0xB0). The key guide (`+0x420` at (1, 0xCE) on `parts/bf/cm_btn_p`; CDesignString 0x136 on the list, 0x138 / 0x137 while marking, 0x139 / 0x13A moving / copying) on a band of colour 1 at 55% to x 190 fading out by 235, 21 high (`FUN_088aa55c`) | Text entry and template names use the stand-in keyboard ("Enter Comments", `0x003DCBD8`). From Save Data: the game opens the PSP's own load list (`CCarryInSaveData`, `FUN_088b6cb0` mode 2); the port asks Story Data / Battle Data in a popup beside the list, then shows that kind's files (the save list Load Game uses) and reads the chosen one without loading it (`savedata_peek_start`). Guesses: the OKE viewer keeps drawing behind the card grid (nothing in the Notes code hides it; not compared with PPSSPP), the cursor's breathing (ported 2026-12-13 as the game's: `lc_cur` tinted grey 0.5 + 0.5 v, v breathing 0.7 .. 1 every 0.6 s, steady under the menus and the keyboard, `FUN_088b4284`; the template and Copy from Card lists' bars breathe their alpha the same way); the cursor picture (the port draws `bf_cur0`, the game `parts/bf/lc_cur`); the scroll bar's thumb jumps instead of sliding; the windows' slide-ins |
| Privacy Level | mode 0xB, `CSecretLevelWnd` (draw `FUN_08a6d6a0`) | Public / Private (0x61 / 0x62) on `bf_swnd2` beside the menu at the cursor's row; circle writes the card header `+0x20`, help 0x2B | The cursor style |

The polish on the model (2026-12-05): `CBattleOkeSetupBody` (`FUN_08859da8`) gives
`COkeObject` a specular power and colour from two tables by the polish level (power
`0x08bd6d10`, 50 at every level; colour `0x08bd6d24`: black, 0x40, 0x80, 0xC0 grey,
white), and the end of `UpdatePaintColor` (`FUN_08a6c3f0`) sets them on every material
drawn with a painted texture (`FUN_08b09204` -> `FUN_08b6269c`, the GMO material's
0x8083 record). The viewer lights the model with the scene's one light (`CLight`,
`FUN_08b17cf4`: directional, diffuse and specular, ambient black, diffuse and specular
white) placed each frame at the eye minus the look-at (`FUN_088fd7f0`, `+0xa4c0`; the
machine code shows the eye there is the turned translation row, so the light comes
from the camera), under a white global ambient. The paint materials' ambient is white
(0x8085), so the lit colour stays full and only the specular shows, added after the
texture (the GMO runtime sends LMODE 1 for a textured layer, `FUN_08b64170`). Level 1 is
black: no shine. Port: `okemodel_set_polish`, `gmo.c` (the material records 0x8083-0x8085),
`oke_view.c` (`lights_on`), GE lighting in `ge.c` (`docs/graphics.md`). The battle model
isn't lit yet, so it has no shine there.

The hardware block (`CHardwareDataBase`, `COkeDataBase + 0x30`): `+0` the emblem (32 x
32, 4 bits a pixel, the even pixel in the low nibble), `+0x200` its 16 colours (R, G, B,
A bytes), `+0x240` body, `+0x244` paint pattern (0-3), `+0x248` / `+0x24C` main and
accent colours (R | G<<8 | B<<16 | A<<24, each 0-100; -1 unset), `+0x250` polish
(0-4), `+0x254` the emblem's places (bits 0-2, `FUN_089ed5b0` / `FUN_089ed580`; the port keeps a borrowed paint pattern in bits 16-23, see above), `+0x258` five
weapons, `+0x26C` their ammo, `+0x280` armour thickness, `+0x284` additional armour,
`+0x288` CPU, `+0x28C` four options, `+0x29C` on-board energy %, `+0x2A0` engine
output %, `+0x2B0` the OKE's picture (48 x 48, 8 bits a pixel) and `+0xBB0` its 256
colours. The card header's `+0x20` is the privacy level, and `COkeDataBase + 0x1A40`
the notes. The weight (`FUN_089edebc`) is the body's `+4`, the energy carried (body `+0xC`
× energy % × 0.2), the armour (`0x08bd5ed8` / `0x08bd6064`: % of the body's weight),
each weapon (`0x08bd5a28`: weight + per-round weight × ammo), each option
(`0x08bd6038`) and the CPU (`0x08bd5fbc` by class + speed × 100 / the fastest's); the
payload (`FUN_089ed624`) is the body's `+8` × engine output %. Under 70% of it is light,
to 100% normal, to 130% heavy, past that too heavy: the shipped arena designs reach
129.96%. `chexa-oke-parts-test` checks these rules against them.

```sh
C="--press 70 down --press 90 circle --press 100 down --press 110 circle --press 130 circle"   # Continue, Battle Data -> top menu
O="--press 200 up --press 210 up --press 220 circle"         # -> OKE Configuration
build/pc-m32/chexa-pc --disc DIR --saves orig/teamtest --startup $C $O --shot 270 orig/oke_top.png \
    --press 280 circle --press 290 down --press 296 down --shot 330 orig/oke_cards.png --frames 340
```

The screens one at a time (frames are 30 a second; the top menu's items are 8 frames
apart from frame 250: 3 downs Customize, 4 Emblems, 5 Name, 6 Notes, 7 Privacy):

```sh
D="--press 250 down --press 258 down --press 266 down --press 274 down"   # -> Emblems
build/pc-m32/chexa-pc --disc DIR --saves COPY_OF_teamtest --startup $C $O $D --press 290 circle \
    --shot 320 orig/oke_emblem.png --frames 325
```

Screenshots in `orig/` (not committed): `oke_card.png`, `oke_energy.png`,
`oke_output.png`, `oke_name.png`, `oke_custom.png`, `oke_design.png`, `oke_color.png`,
`oke_polish.png`, `oke_emblem*.png` (with `_samples`, `_user`, `_range*`), `oke_card_emblem.png` (an edit on the card),
`oke_notes*.png`, `oke_privacy*.png`. Saving through the System Menu and loading
again keeps the changes (checked with Privacy Level).

#### Software Setup

`src/game/oke_soft.c` (the screen), `src/game/oke_param.c` (the parameter sub-menus)
and `src/game/pgchip_edit.c` (the rules, no drawing), from `CSoftDesignMngr` with `CPgChipWnd`, `CPgChipSelectWnd` and `CPgChipConnectWnd`.
Text is `CSoftString` (`0x08c8aba0`, 0x2A3 strings, `FUN_08aa14f8`), the chip names
`PGCHIP`'s (`0x08c85100`), pictures `parts/soft/` by `CSoftPicture`'s name table
(`0x08c8aad8`). All of it is read from your EBOOT and disc when the screen opens.

The editor works on a copy of the card's software block, normalized as the game does
on opening (`NormalizeArea`); leaving Software Setup (cross on its menu) normalizes it
again and writes it into the save's card, from where a battle copies it and the System
Menu saves it. `chexa-chip-edit-test` loads a design, edits it, saves Battle Data,
reloads it and checks that nothing changed, then fights a program written with the
editor's functions and checks the interpreter runs exactly its chips. It also reads
every listed parameter of every chip of the shipped designs (26266 values, 166
angles) and writes it back unchanged, and runs 20000 random range edits checking they
stay in the game's bounds.

| Part | Game | Real | Stand-in |
|---|---|---|---|
| Menu | `setupTopMenu` `FUN_08a79b8c`, `UpdateModeTopMenu` `FUN_08a851f4` | The ten items (`CSoftString` 0x12-0x1B, help 0x231-0x23A), each on its menu-limit word 0x22 + item, so Battle Mode hides Example Solution; cross leaves | The menu's place (the OKE Configuration menu's); the exit's test-team checks (`FUN_08a816cc` / `FUN_08a817d4`) aren't made |
| The chip areas | `CPgChipWnd` (`Create` `FUN_08a25f84`), tiles `FUN_08a0c008`, faces `FUN_08a13430`, arrows `FUN_08a13468` | The three areas side by side at full size (zoom 1.0, the window at screen (0, 0)): main, then sub 1 over sub 2; cell c of an area at 0x50 c + 0x2D (`FUN_08a20840`); the cursor crossing between them. **Scrolling** (`FUN_08a2e854`): the cursor's 0x40 square is kept in a box from (0x50, 0x50), 0x70 high, whose right edge is 0x10 short of the mini-map (and at least 0x50 from the screen's edge); leaving it moves the whole grid by the overshoot, with no clamp at the areas' edges (`soft_scroll_box`). **Mini-map** (`CPgChipWnd::CInfoWnd`, create `FUN_08a2d4ec`, draw `FUN_08a1fbd4`): only for the layouts `FUN_08a1ff4c` knows (main 4, 6 or 10 alone: layouts 0-2; 15 with two 7s: layout 3); at the top right (x 0x1E0 - width); columns main (+ 1 + sub 1), rows main (or sub 1 + 1 + sub 2); size 2 x offset + (cell + step) x count from `0x08c206ce` / `0x08c20650` / `0x08c2074c`; drawn as the layout's background (picture type 39 + layout: `sd_minw2`-`5`), each chip that isn't a Return and has an exit as a small cell of `sd_minw0` (column by branch direction, row by exit direction, `0x08c204a0`, from the layout's start `0x08c205d0`; palette frame by kind `0x08c20514`), the cursor as an added nine-slice of `sd_minw1` in FC 7F 6A, and the part of the grid on screen as an added white nine-slice of `sd_minw1` (`FUN_08a2dab8`, with the adjustments at `0x08c20d36` / `0x08c20d46`). The game's picture types are `soft_pic`'s index + 4 (`FUN_08a9d03c` reads the names from `0x08c8aac8`), `sd_chip0` tiles by kind (table `0x08c1ea30`: the faded row for chips switched off, the Return and blank tiles), the exit arrows from `sd_cara0` (records `0x08c1e91e`, picked by processing mode and direction `0x08c1f228`, the branch's row and the faded column), `START` (`sd_start`) over the start, the chip's main glyph from `sd_cicn0` (glyph records `0x08c1df90`, the twelve placements of `0x08c1ea78`, the per-type tables of the face routines) and every routine's smaller marks (`face_extra`: numbers by IntegerDraw / Centring / RightDraw `FUN_08a0d2d8` / `d43c` / `d524`, hundredths `FUN_08a0d744`, unit marks `0x08c1ed8c`, counter names centred in five letters `FUN_08a0f660`, Counter Input's 44 source pictures `0x08c1ee28`, the weapon and count pair `FUN_08a0efc4` / `f2b4`: Shoot Reticle "W1 10", Start Reticle "ON" over "W1", Special Move's number, ...); Button Assignment's pad (`FUN_08a12e5c`: for each of the 10 buttons, bit i of the chip's u16 at +2, masked 0x3FF, picks the off or lit glyph from the table at `0x08c1edc4`, 8 bytes a button: off glyph, lit glyph, x, y; then the mode's label, glyph `0x08c1ee14[byte +4]` in placement 11: ALL, ANY, ANY F, ANY L, ANY C). The same drawing serves the grid and the chip list. `chexa-chip-face-test` renders every type and checks each draws a face | The game's cursor glides to its cell while the grid jumps; the port moves its cursor at once and eases the grid (a stand-in). Layouts 0 and 1 compute to 76 x 76 but their backgrounds (`sd_minw2` / `3`) are 96 x 80: not understood, the port draws them as the game's code says (not checked on PPSSPP). The mini-map's cursor in the other modes (Select Area, move / copy: `FUN_08a2e41c`, `FUN_08a2e13c`, `FUN_08a1ff14`, `FUN_08a1ff30`) isn't ported: the plain cursor shows. The title bands are drawn over the grid (the port's choice). **Zoom (the port's, not the game's):** SELECT cycles 100 % / 75 % / 50 % / 33 % / Fit in the grid modes; zoomed out, the same scroll box works in screen pixels, a side that fits is centred, and Fit centres the whole grid between the title band and the help line, left of x 304 and the mini-map; the mini-map's visible-part frame follows the zoom; "SELECT Zoom n%" shows (only while zoomed out, 2026-12-06) at the right end of the button-guide strip, a line higher when the game's guide reaches it (`chexa-soft-zoom-test`). The floor tiles are placed in double precision and each runs to where the next starts, so no 1-pixel seam shows the background (a float rounding seam drew light lines across the grid). Each area is drawn as `CAreaWnd` does: the floor (`FUN_08a2c7d4`: `sd_soct0`-`3` tiled on the 0x50 pitch from cell -1 to the width, clipped to the window) under the chips, empty cells showing the floor (the chips function `FUN_08a2b3d8` skips them), and the frame over them (`FUN_08a2cddc`: `sd_wind1` cut 0x25 / 0x2B from its sides, edges repeated), checked against the owner's PPSSPP shot. The chip under the cursor is described on the help line, as the game does (see the Edit Chips row); the port's old status box (cell, chip name, error under the mini-map) is gone. The per-type tables hold s32 words: the low halfword is the glyph, byte 2 the sprite's flip bits (1: mirrored, so Rotate left's arrow turns the other way) and byte 3 its corner (a quarter turn: Move's sideways arrows, drawn by the GE's turned sprite, see docs/graphics.md; before 2026-12-06 the port mirrored them, so Left showed down and Right up) (`FUN_08a0d2b0` splits them, `FUN_08a0c9f8` passes them to the sprite). Move / Rotate (0x1E / 0x1F, `FUN_08a10938` / `FUN_08a10a4c`) add the infinity mark (glyph 0xE0) when their s16 at +4 is 0, else the number centred in 3 digit places (`FUN_08a0d43c`, digits glyph 0xAC + d) and its unit (Move glyph 0xD0, Rotate the degree mark 0x104); Halt (`FUN_08a10760`) adds its time (byte 2, right-aligned, `FUN_08a0d524`) and the "s" (0x16A), giving "STOP 14/30s"; Wait (`FUN_08a10820`) adds the picture of its condition (table `0x08c1eed8` by byte 2: ALL, MOVE, ...). `chexa-chip-face-test` checks each of these changes the face, and the same for ten more routines' marks. **Range pictures** (2026-12-05, `FUN_08a0eea8`, routine table `0x08c1ed68` by bit 0 of the range's first byte): a fan (`FUN_08a0dd10`: glyph 0x6F in the chip's colour, then a white (`DAT_08c852d8`) triangle strip between the near and far distances, radius 7 for the far, 36 degrees a step, width rounded up to 18-degree steps) or a box (`FUN_08a0e0a8`: glyph 0x70, a white sprite of the area, steps x 8/110, clipped to +/-110), with the distances right of it (`FUN_08a0db64`: 3 digits right-aligned and "M"; far over near, a box x over y); routine 1 puts the picture's middle 0x23 down (chips 0x0C, 0x0D, 0x0E, 0x14, 0x26, 0x2E), routine 2 three-eighths of the glyph lower (0x0B, 0x13, and 0x2F with byte 6 = 1 at X + 2 without labels). **Angle dials** (`FUN_08a0e3ac` / `FUN_08a0e5d4`): Select and Fire (`FUN_08a11018`) and Move Reticle (`FUN_08a13044`) draw glyph 0x6F with a needle 7 long and 2 wide for the direction and glyph 0x75 with one for the elevation, in the chip's colour. Checked against the owner's PPSSPP shots of the Conditional Branch picker and the Move Reticle chip |
| Edit Chips | mode 3, `FUN_08a7d644` | Circle on an empty cell or a Return opens the chip list, on a chip its parameter sub-menu (or, for the few types without parameters, its exit step); R / L turn the exit / branch to the next free direction (`FUN_08a197b8` / `FUN_08a1a008`); triangle starts selecting chips one by one (mode 6: triangle toggles, square deletes, circle opens Move / Copy / Delete); the help line (`FUN_08a95424`, mode 3) shows "Place a program chip." (0x24A) on an empty cell or a Return, the chip's error in red (0x28D-0x291, colour 1 of `0x08bf1028`), else a sentence built from the chip's settings (`MakePgChipHelp` `FUN_08a96f9c`, `src/game/chip_help.c`: a CSoftString format per type, 0x1B8-0x230, filled with its numbers, the texts of its choices, counter names and OKE types; "Fire 10 shot(s) of Weapon 1 in Normal Mode.", matching the owner's PPSSPP shot); the parameter menu (modes 0x13-0x19) shows the edited chip's sentence, Move and Rotate with their third line, and in red 0x292 / 0x293 on Processing Mode for an endless Move / Rotate; the chip list keeps the type's line (0x257 + type); the button guide over the help line (`CKeyGuideWnd`, `UpdateKeyGuide` `FUN_08a94ae4`, `parts/soft/cm_btn_p.gim`, at (2, 0xCE)): CSoftString 0x193 on an empty cell, 0x194 on a Return, 0x195 on a chip, 0x196 on a judge (adds L Rotate Branch); in the other modes 0x19E (chip list, right-aligned at 0x1DE), 0x1A1 / 0x1A2 (picking: Select / Unselect), 0x197 (Move Start Location, with a sub-program), 0x1B6 / 0x1B7 (exit step) | Square (Pull / Drag, mode 0xD) is ported (see docs/program-format.md, "Pull and Drag"; not yet compared with PPSSPP); the paste modes' guides (0x198-0x19D: flip and turn) aren't shown, since the port can't flip or turn a block |
| The chip list | `CPgChipSelectWnd` `FUN_08a16bc8` / `FUN_08a151f0`, the page rule `FUN_08a155f8` / `FUN_0889ecdc` | Five pages (`sd_tag0a`-`4a`), L / R switch, a page holds the types of its kind and page 4 all of them. In Story Mode (the play mode word `CCarnageHeart + 0x8A410` = 1) only the chips the stock owns (`+0x220` + 4 × type = 2), which the story scripts' op 0x10 entries 151-202 set: day 1 (`tutorial_a`) Button Input, Button Assignment and Attack, all 52 by `tutorial_m`; in Battle Mode and after the story all of them; `--unlock-all` offers all of them in Story Mode too. Each page is a scrolling list of 6 columns of chips at full size (0x40 a cell, zoom 1.0) in a window 6 × 0x40 + 0x13 wide, 0xB6 high, at y 0x16; page and cursor per page kept in the save (`CSoftwareSceneDataBase` at `+0x41370`: `+0x1B0`, `+0x1B4`), the type's help line | Layout from the game (`FUN_08a16bc8`, draw `FUN_08a1736c`): the window at (0x28, 0x16) on CDesignPicture 0xCF-0xD3; the tabs (`FUN_08a14e28`) above its top edge at x + 4 + 0x48 per page, pictures `sd_tag3a`, `1a`, `0a`, `2a`, `4a` for pages 0-4 (Process, Conditional Branch, Action Order, Direction Order, All Sorts), the others at half brightness and the current one in front, drawn over the title band; the page clipped to (x + 8, y + 6, w - 0x11, h - 0xD), chips from (9, 7); the name window (`FUN_08a16870`, 0xD8 x 0x14 under the window, name at +9 in colour 8, `FUN_08a16a74`); the scroll bar (part 0x42 at w - 2, h + 1 tall). Checked against the owner's PPSSPP shot. Stand-ins: the page scrolls by rows (the game by pixels, `FUN_08a14d24`), the cursor (the game's is `sd_crsl7` / `sd_csys0`); chips that don't fit the cell (`FUN_08a156a0`) aren't greyed. The port used to squeeze 9 columns at 0.42 scale, which garbled the faces' one-pixel glyph art (on Linux and Windows alike) |
| Placing and wiring | `FUN_08a194c4`, the exit step mode 0x1A `FUN_08a85770` | The chip is copied from the save's remembered chip of that type (`+0x41370`, one per type, written when a placement finishes, `FUN_08a1cbd8`; built by `FUN_0889c724` in a new game, computed defaults `FUN_089fcd54` when the block is blank); the d-pad sets the exit (two keys a diagonal), L / R turn it, circle finishes, cross goes on to the branch for judges; Returns appear and go, bits 6 / 7 follow | The arrows' animation |
| Parameter sub-menu | mode 0x13: `SetupSubMenu` `FUN_08a8ddbc`, `UpdateModeSubMenu` `FUN_08a854fc`, circle `FUN_08a87894` | Each type's list of sub-menus (table `0x08c2dcfc`: up to 8 of the 0x4D kinds, Confirm last), labelled through `0x08c2e494`; it edits a copy of the chip. From the chip list the chip is placed only on Confirm, and cross keeps it as the type's remembered chip and goes back to the list; on a placed chip cross puts the copy back on the cell. Confirm goes on to the exit step. Left jumps to Confirm. Layout: the menu is a `CTopMenuWnd` of parts 8 / 9 at (0, 0x1C), items 19 apart; `CPgChipRefWnd` (`FUN_08a13b08`, draw `FUN_08a13dc4`) is a striped window 0x52 x 0x4A at x 0 sitting on the help window, sd_wind6 behind the chip at (12, 6); `CPgChipInfoWnd` (`FUN_08a06084`, inside `FUN_08a03984` / `FUN_08a063f0` / `FUN_08a03c24`) runs from x 0x52 to 0x1E8 with the values in up to 2 columns of 4 rows: labels (0, 7, 13, 13) colour 8, text values (0, 6, 12, 13) 0xFFB2916B, numbers in sd_num2 digits 9 apart with their sd_tani0 unit (`FUN_08a09a30`), and a white bar fading in under the cursor's row (`FUN_08a05a4c`, 1/6 s). The status window isn't shown here (PPSSPP shot). Button Input with no button refuses to close (warning 0x18E, mode 0x2E); an endless Move / Rotate refuses Processing Mode | The value windows' places are the game's (2026-12-06, `FUN_08a9578c`): x is the selected button's width plus a twentieth of it twice, less 1 (`FUN_08896950`), y the item's y - 2, kept between 0x1C and the info panel's top + 1. The lists are a popup of part 0x99 (`CListWnd` `FUN_08a8b290` / `FUN_0893e3b4`: width max(0x8C, text + 0x17), up to 8 rows, cursor 3F3F3F at the pulse); Assign Button's checklist a `CPopupMenu` (`FUN_08a8c4bc`, width text + 0xC, marks in C79F83); the dials a `CNumListWnd` (`FUN_089e10e0` / `FUN_089e2b14` / `FUN_089e2dac`: window 0x8C wide, `sd_wind4` number box 0x12 high, `sd_num1` digits, `sd_tani0` unit, arrows 0xA3 / 0xA4 while the value can go up / down). Checked on cloud shots against the owner's PPSSPP shots of Scan for OKE's Unit Attribute, Number of OKEs, Branch Condition and Specify Range popups and the Button Assignment checklist. **Animations** (2026-12-13, `FUN_08a84270`, `FUN_08a8e358`): opening the sub-menu fades `CPgChipRefWnd` and `CPgChipInfoWnd` in over 1/6 s (`FUN_08a1377c` / `FUN_08a03550`); each value window (list, checklist, dial, and mode 0x15's second dial) comes in from half its width to the right and fades in, both over 1/12 s (`FUN_0893c5d0` / `FUN_0893c70c`, `FUN_08a6df74` / `FUN_08a6e0b0`, `FUN_089e1624` / `FUN_089e1760`); the info list fades in over 1/12 s (`FUN_08917230`), also when the same list opens again; a list's cursor slides to its row over 1/6 s, 1/60 s when it goes round (`FUN_0893cd14` -> `FUN_0893e2ac`), with the white text cut to the bar, and a held up / down stops at the ends (a fresh press goes round). The port fades a whole window by one alpha for all its pieces (`draw_alpha_set`, `picture.c`). Assign Button's checklist (`CPopupMenu` update `FUN_08a700c0`) moves its cursor the same way (`FUN_08a6fa7c`: 1/6 s a step, 1/60 s going round, only on a fresh press; held stops at the ends; 2026-12-13). Not ported: the tick mark's own 1/12 s change (`FUN_08a6ee2c` on triangle; what it drives in the draw wasn't found), and a value list longer than 8 rows still scrolls at once (the CListWnd's scroll wasn't read). The minus sign's picture place is a guess. The range / angle pictures in the value panel's left column are a text stand-in |
| Value windows | mode 0x14 `FUN_08a7e600`, confirm `FUN_08a92db0`; `GetSubMenuValue` / `SetSubMenuValue` `FUN_08a959c8` / `FUN_08a96284` | Where every value lives in the chip (one table in `pgchip_edit.c`). The lists' text from their `CSoftString` tables (44 of them, e.g. `0x08c353c8` Action Status), the weapon abilities (`CEquipmentName`), the OKE types (`COkeName`) and the program's counter names. Entries past the body's weapons / options and the sub-program choice on CPUs below class 3 (`0x08bd5f68`) are greyed and refused (`FUN_08a8b56c`, `FUN_08aa2640`). The dials take the game's min / max (`FUN_08a8a4b8` / `FUN_08a8a7ac`), step and unit picture (`sd_tani0`, rectangles at `0x08c40c60`): up / down by the step, a fresh press past an end goes round, a held one stops. Assign Button's checklist (triangle toggles, a 10-bit mask). **Info list** (2026-12-12, `FUN_08a88ba4`, a `CInfoListWnd` `FUN_0891820c` at +0x7e0): beside some value windows a striped window (parts 0xCF-0xD3) 0xC2 wide at (0x1E3 - 0xC2, 0) lists what the numbers stand for on this OKE, each row `sd_wifrm` with its number in `sd_num3` digits and the text (8 / 0xE wide, 0x10 high, colour 8) 0x16 apart: Weapon Number etc. (0x13, 0x43, 0x45; not for chip 0x18) the fitted weapons by name, 5 rows (`FUN_08a8d130`); Option Number (0x1A) the options, 4 rows; Attack (0x11) the body's attacks, 3 rows; Lock-On type (0x22) 0 Cancel Lock-On, 1-37 the owned bodies, then the body types, 5 a page; Weapon / Option (0x39) the weapons and, once chip 0x2D is offered, the options, 5 a page. Rows past the body's slots say "----" (CSoftString 0x17B). With more than one page `sd_cnt`'s arrows show and L / R turn the page (held stops at the ends, a fresh press goes round, `FUN_089175e0`). Checked on a cloud shot of Start Reticle against the owner's PPSSPP shot; it fades in over 1/12 s (2026-12-13); the Lock-On and Weapon / Option pages were not shot. "Value" (Counter chips) and "Specify Altitude" open a second dial (mode 0x15) and write both | Left / right choose which digit up / down changes, in place of the number pad triangle opens in the game (mode 0x16); triangle on Alert Sound logs instead of playing it |
| Range editor | mode 0x17: `FUN_08a87ea0`, `FUN_08a87fc8`, input `FUN_08a9fa58`; `PGCHIP::CRange` | The shape (Polar / Cartesian, `0x08c35634`) with the game's conversion between them (`FUN_089fc9ac`); a sector's bearing and outer distance on the d-pad, its half-width and inner distance with R held; a rectangle's place, or its width and depth with R; L held goes on to the next scale level or quarter turn; the game's clamps; the guide lines 0x1AE-0x1B5  **Full screen, the game's 3D view** (2026-12-05, `CSoftRangeWnd` `FUN_08a9ec84`, `src/game/soft_angle.c`): the floor of the shape (fan: `circle`, `circle050`; box: `square`, `square050`) with two distance labels (`n025`..`n800`), by the table at `0x08c30af8` for the range's scale level (`FUN_08a9dac0`: a fan's far step, a box's farther side; `PGCHIP::CRange`'s levels start at steps 0 / 25 / 50 / 70 / 90 = 0 / 50 / 100 / 200 / 400 m); the floor and rings scaled by 2^level, the labels moved x -16.2 / -39.2 first (`FUN_08aa0404`), the floor greyed by level (`0x08c30b98`: 255, 205, 164, 131, 105); the camera of the direction view with its centre y -14 x 2^level and 140 x 2^level back (`FUN_08a9def4`). A level change eases the camera over 1/3 s (sine) and cross-fades the old level's models out. The range itself (`FUN_08aa09b8`) is a strip on the floor (y 0.2) in metres, yellow FF00C0C0 at the near edge and red FF0000C0 at the far (`0x08c307a0`), added on: a fan every 2 degrees, a box clipped to the largest step's distance. The card's OKE in the middle. The value window (`CInfoWnd` `FUN_08a9e18c` / `FUN_08a9e418`) at the top right: Long, Short, Direct., Width or Breadth, Height, X Loc., Y Loc. (CSoftString 9-0x11) with `sd_num2` digits and units. The parameter screen's info panel draws the range picture (`FUN_08a044d0`: `sd_csys0` / picture 0xC, the fan `FUN_08a08400` or box `FUN_08a08e78` added on in FF417560, the orange frame (picture 8 / 9) fading in while the cursor is on Specify Range) with the same four rows. Compared with the owner's PPSSPP shots: rings, labels, sector, box, value window and info panel match | The stick turns the camera as in the direction view (see that row, its 1/6 s ease is ported); the floor looks a little lighter than PPSSPP's at the higher levels (the model colour at CGmo +0x40 is applied as a multiply, a guess); the cross-fade's per-frame alpha is the port's (the game's update wasn't traced) |
| Direction / elevation | modes 0x18 / 0x19: `FUN_08a88584` / `FUN_08a88894`, input `FUN_08a99954` / `FUN_08a9b490`; views `CSoftDirectionWnd` (`FUN_08a98edc`, draw `FUN_08a9941c`) / `CSoftElevationWnd`, `src/game/soft_angle.c` | Select and Fire (2 degree units), Move Reticle and Turn Turret (hundredths, step 1 or 0.1 degree by its byte 2): direction wraps at 360 and L goes on to the quarter; elevation -90..90, a fresh press going round, a held one stopping. **Full screen, the game's 3D views** (2026-12-05): the grid isn't drawn. Direction: the models `CSoftModel` 4, 3, 5, 6, 12 (`circle`, `circle050`, `n025`, `n050`, `arrow` from `parts/soft/gmo/`, names at `0x08c8aa90`; their labels are TIM2 pictures inside the GMO, now decoded by `gmo.c`), `n025` / `n050` moved x -16.2 / -39.2, the arrow turned about -Y by (direction + 90) degrees, the card's OKE turned half round; camera `FUN_08a99d14` (pitch -30 degrees, yaw -45, centre y -14, 140 back), 30 degree field, near 60, far 3000; the floor pieces drawn without depth writes. Elevation: `bundoki` and `arrow`, camera (0, -180 degrees, -10.8, 230), the arrow turned about -Z. The value box (`Direct.` / `Elevat.`): direction at (0x1E0 - w - 1, 4), elevation at (0x8B, 0x62), height text + 0x10. Titles CSoftString 0x26 / 0x27 (range 0x25). Key guides by `UpdateKeyGuide` `FUN_08a94ae4`: 0x1AB (0x1AC with L held) for direction, 0x1AD for elevation; the value windows' 0x1A3-0x1AA, right-aligned on the sub 0x39 or a 6+ item menu, above the info window in modes 0x14 / 0x15. The parameter screen's info panel (`CPgChipRefWnd` at x -4, info window from x 0x4E) draws the angle pictures (`FUN_08a04698` / `FUN_08a070c4` / `FUN_08a07a40`: `sd_csys0` and `sd_csys2` with an additive needle 22.5 long in FF417560) and their labels. Compared with the owner's PPSSPP shots: compass, labels, arrow, OKE and value box match. **Stick camera** (2026-12-13, `CAnalogRotator` `FUN_08b04840` / `FUN_08b048f8`, made with 0.0212 / 0.0159 rad and `DAT_08c45e38` = 1/6 s by `FUN_08a9941c` and the range view's `FUN_08a9d730`; used by `FUN_08a9974c` / `FUN_08a9ef78`): the stick byte reads as a level (`FUN_08b050ec`): still within 64 of the centre, then 1..63 out to the edge; each frame the yaw turns by 0.0212 x level / 63 rad and the pitch by 0.0159 x level / 63 (pitch held to +-90 degrees, yaw wraps); when the level changes the speed eases from the speed it has now to the new one over 1/6 s with a half-sine (`FUN_08b04ce4` / `FUN_08b04e8c`), the change frame still turning at the old speed. The elevation view has no stick camera. | The stick camera is per frame as in the game (the port's frames are 1/60 s; at another frame rate it turns at another speed, as the game would); that the stick byte is the raw analog value is read from the call chain (`FUN_08b0ebb4` / `FUN_08b0ebfc`), not checked against PPSSPP. The value box looks about 1 px taller than PPSSPP's (not chased). The info panel's range pictures (`FUN_08a044d0`: `FUN_08a08400` fan / `FUN_08a08e78` box, with their fade) aren't ported yet: the range stays text there |
| Undo | `FUN_08a18c50`, `CPgChipAreaBufferBackup` | One step back | |
| Select Area | mode 4, menu mode 0x11 | A rectangle in one area, then Move, Copy (pasted with the cursor at its top-left; cells off the area are dropped, the block's blanks leave what's there), Delete or Save Macro. The menu (also after picking chips one by one) is a `CTopMenuWnd` column at (0, 0x1C) on `bf_menb2` / `bf_menl2`, 19 px apart, CSoftString 0x1C-0x1F (2026-12-06). Selected cells draw with the pale tile set (`FUN_08a0c008` mode 1, as `CPgChipWnd`'s draw `FUN_08a2b9c0`), with a `bf_cur0` frame round the selection's bounds; checked on the owner's PPSSPP shots | Flipping / turning the block while pasting; the menu's open slide |
| Save Macro | modes 0x1D (a range) / 0x1E (chips picked one by one), list `FUN_08a891ec`, name `FUN_08a89ef0`, stored by `FUN_08a94670` | The 8 macros of `CSoftwareSceneDataBase + 0x1C8` (0x72C each, `PGCHIP::tagMACRO`: `+0` saved, `+4` up to 15 x 15 chips row after row, `+0x70C` w, `+0x710` h, `+0x714` the name, up to 0x14 bytes; "Macro1".. "Macro8" on a new game, `FUN_0889c724` / `FUN_08a0bce0`), the cursor on the first empty one; circle opens the keyboard titled 0x17E "Macro Name" (10 characters) on its name; OK stores the selection (w and h 1-15, `FUN_08a0ba70`; for picked chips the cells not picked are blanks with byte 2 set) and the name, then back to Select Area (a range) or Edit Chips with the picks let go; cross goes back to the range menu; help 0x243. Saved with the shared block | The list's window (the game's is a menu at the menu's place, `FUN_0893e3b4`); the keyboard is the port's |
| Paste Macro | mode 0x1F, list `FUN_08a8955c`, `FUN_08a7edc8`, `FUN_08a8983c` | The same list, the cursor on the first saved one; circle lifts a saved macro (`FUN_08a8020c`) to be pasted at the cursor as Copy's block is (mode 0xE begun with 0x1F), and pasting or cross there comes back to the list; an empty macro gives the error sound; cross goes back to the menu | As Save Macro's |
| Move Start Location | mode 0xF | Left / right move the start along the top row, L / R pick the area | |
| Change Counter Name | mode 0x1B | The eight counters (0x12A-0x131, default names `CNT_A`.. `0x08c850b8`), the keyboard titled 0x17D, A-Z and 0-9 only (0x189), up to 5 characters | The keyboard is the port's (see "On-screen keyboard") |
| Copy from Card | modes 0x20-0x26 (enter `FUN_08a83b64`: 0x20 `FUN_08a7c200` / `FUN_08a89a44`, 0x21 `FUN_08a7c270`, 0x22 `FUN_08a84708`, 0x23 `FUN_08a7c3ac`, 0x24 `FUN_08a7c498` / `FUN_08a86448`, 0x25 `FUN_08a84ac8`, 0x26 `FUN_08a7c5b8`; input `FUN_08a89de8`, `FUN_08a7eed0`, `FUN_08a7f0fc`, `FUN_08a7f154`) | Mode 0x20: a list beside the menu on the frame of part 0x99, at least 0x8C wide: CSoftString 0x20 "From Another OKE Card" and 0x21 "From Save Data", help 0x244 / 0x245. From Another OKE Card (0x21): the 32 cards with the card window from the card being edited, title 0x20; refuses the card being edited (0x186), blank cards (0x184) and private installed ones (0x185); asks 0x182, or 0x183 when the CPU is smaller and chips will be cut. From Save Data (0x23, title "Software Setup"): a Story or Battle Data file read without loading it (`CDataCarryInBackup` `FUN_088b6124`: the other save stands in this save's place, this save kept aside); its 32 cards from the first, title 0x21 (0x24), the same refusals but the card being edited, and the same question (0x25: the other card's program over this card's, `FUN_08a84ac8`); Yes copies and puts this save's cards back; cross on either list sets "Software Setup" and goes back to the two ways (2026-12-13) | The refusals are shown on the help line, not in the game's dialog (`FUN_08a7c5b8`, CDialogWnd +0x7FC); the system's save list is the port's two plain menus (the kind, then the files), as Continue's and Notes' Copy from Card |
| Delete All | mode 0x2C, `ClearArea` `FUN_08a18ce4` | Asks 0x181, then every cell blank and a Return on each start | |
| Start Test Program | mode 0x2D, `FUN_08a80fd0`, `FUN_08a7a170`, `CSoftDesignFlow` | Offered only while no snapshot picture is pending (`+0x79c`). Asks CSoftString 0x187 "Start Test Program?" when the edited card is in one of the Test Program teams, else 0x188 ("... without the OKE in progress?"), cursor on No; the menu and the item's help stay on screen under the dialog. Yes closes the editor (the program goes back into the card) and runs the test battle with the Test Program's current settings (teams, map, time), the same battle as Battle > Test Program; after it Software Setup's menu opens again (`soft_resume`). Checked in the cloud against the owner's PPSSPP shot of the dialog | With an empty enemy or friend team the port shows the Test Program screen's message ("There's no OKEs on the enemy team.") with the error sound (the port's choice, the game's path for this wasn't traced); the music played on return is a guess (`music_design`). **Port option, on by default:** the edited card always fights as Friend 1 and the question is always 0x187, an empty Friend team is allowed ([mod-features/test-program-oke-in-progress.md](mod-features/test-program-oke-in-progress.md)) |
| Example Solution | modes 0x27-0x2A, `CLectureSampleAnswers` (`src/game/soft_example.c`), listed test `FUN_08934164` | The list comes from the disc's `preset/lecture/answers.conf` (36 answers: lesson number, file, copy type, comment). An answer is listed when its lesson's card is finished or it is the current lesson; its title is the lesson record whose number (+0) is the answer's lesson; the help line shows its comment. The list is a `CListWnd` (part 0x99, width max(0x8C, widest + 0x17), rows while 15 n + 7 < 0xCB) at the item's right edge - 1 and y - 2. Circle asks by copy type: 0 = program only, cut to the card's grid (0x18A, or 0x18B when chips would be lost; Undo can take it back); 1 = program and hardware (0x18C: body, CPU, armour, weapons and ammo, energy, output, options, the 0xD00 bytes at hw +0x2B0; colours reset); 2 = as 1 plus the notes (0x18D). With nothing listed the item is greyed with help 0x2A2. Battle Mode's menu limit word hides the item (as the game). Titles, width, place and comment checked against the owner's PPSSPP shot; types 0 and 2 pasted in the cloud | The list's slide-in; the lesson script the game can run after a paste (mode 0x35); the viewer flag `FUN_0889e264` / `FUN_088bd180`. The bottom bound of the list (223) is measured from PPSSPP, not read |

The rules (`pgchip_edit.c`, written up in `docs/program-format.md` "Editing") were
checked on every shipped design: normalizing the 307 programs of the 205 preset
records changes nothing except bit 7 on the blank cells and Returns of 66 programs,
which were shipped without it.

```sh
S="--press 250 down --press 258 down --press 266 circle"   # top menu -> Software
build/pc-m32/chexa-pc --disc DIR --saves COPY_OF_teamtest --startup $C $O $S \
    --press 290 circle --press 300 down --press 308 right --press 316 circle --press 326 r \
    --press 336 right --press 346 circle --press 356 left --shot 380 orig/chipedit_3_connect.png --frames 385
```

Screenshots in `orig/` (not committed): `chipedit_1_menu.png`, `chipedit_1_grid.png`,
`chipedit_2_list.png` (page 1, judges), `chipedit_3_connect.png` (a judge placed, its
branch being set), `chipedit_3_placed.png`, `chipedit_4_back.png`,
`chipedit_5_area.png` (Select Area's menu), `chipedit_5_paste.png`,
`chipedit_6_copy.png`; the parameter sub-menus `chipparam_1_menu.png` (Action
Assessment), `chipparam_2_list.png` (Action Status), `chipparam_4_dial.png` (Halt Time
with its unit), `chipparam_5_placed.png` (placed on Confirm, reopened),
`chipparam_6_usable.png` (Weapon/Option, greyed past the body's weapons),
`chipparam_7_range_edit.png` / `chipparam_7_rect.png` (the range editor, both shapes),
`chipparam_8_direction.png` / `chipparam_8_elevation.png`, `chipparam_9_check.png`
(Assign Button), `chipparam_9_warn.png` (0x18E), `chipparam_10_value.png` (mode 0x15).
There is no screenshot of the real game to compare with, so
the layout is the port's.

#### System Menu

`CSystemMngr` (`src/product/systemmngr.cpp`), opened by the top menu's System Menu in
Battle Mode and on the Story Mode hub (after the hub's hidden script for menu 0x46).
Code: `battle_menu.c` (`SCR_SYSTEM`).

| Part | Game | Ported | Not ported / port's |
|---|---|---|---|
| The menu | Initialize `FUN_08ab9e50`; items `FUN_0893b54c` (ids 0-8 from `0x08bfe4cc`); input `FUN_08ab6420` (mode 1) | A CTopMenuWnd at (0, 0x1C). An item shows when its menu limit word 0x67 + id (`CMenuLimitDataBase + 0x19C`, `FUN_0895e874`) isn't 0, with the new mark at 2. Text design string 0xA7 + id, help 0xB8 + id. Cross goes back to the top menu | The title is "System" with colour 6 (see "Title bands") |
| 0 Save Game | mode 0x18 `FUN_08ab60bc`: `CSaveMngr` exec 5 | The file list at once (no question): a file to save over or New Data with the save-name keyboard (see "Save data") | |
| 6 Change Player Name | mode 9 `FUN_08ab5ac4`, its end `FUN_08ab7258` | The keyboard titled "Enter Player Name" (`0x08c3bb1c`) on the name, up to 12 characters. OK copies it into the Battle Mode block (`+0x860F0`) and into the owner's name (`+0x269`) of every team card of the player's (status 1); either way back to the menu | The keyboard is the port's stand-in |
| 8 Title Screen | mode 2 `FUN_08ab5224` (question design string 0x6A), `FUN_08ab6908` | Yes ends the System Menu and goes back to the title (Battle Mode and Story Mode) | The cursor starts on No (the game's start isn't read) |
| 1 Load Game | mode 4 `FUN_08ab53a4` / `FUN_08abb0b8`: the PSP load list (`FUN_08b23e4c`) on both the Story Data and Battle Data names (`FUN_08a61820`); once a file is in, the game mode follows its kind (`FUN_0889ddb0`) and the System Menu ends with result 1, which restarts that mode | A Story Data / Battle Data popup at (0x8C, the item's row x 0x13 + 0x1A), then the port's file list (as Continue); the loaded save restarts Battle Mode or Story Mode | The popup and list are the port's stand-ins for the PSP's load list (the owner chose to keep the port's save layout, 2026-12-05) |
| 2 Sound Levels | mode 5 `FUN_08ab5450`; `CSoundVolumeWnd` (ctor `FUN_08aa2e6c`, Create `FUN_08aa3004`, input `FUN_08aa3bf8`, draw `FUN_08aa4270`) | The window at (0x8C, row x 0x13 + 0x1A), 0x109 x 0x3D, frame part 0x9D; rows BGM / SE / VOICE 0x11 apart (parts 0x45-0x4A, track 0x43 / 0x44, bar 0x3F + row stretched to the value 0-0x80). Up / down, left / right by one (wraps on a fresh press), sound 0x10 / 9; triangle on VOICE plays the sample voice (key guide 0x105); cross closes. The value is the system data's +0 / +4 / +8 x 128; each goes into its sound category at once and at start-up (`FUN_08b35770` music, `FUN_08b3551c` effects, `FUN_08b359e4` voice) | A new system block has the voice at 0 (`FUN_0889c0c0`) while voices are heard on the PSP, which isn't understood: the port turns a block still at the untouched defaults (1, 1, 0) into voice 1 at start-up (port's choice). The cursor bar's colour and slide are guesses. The game's Total Play Time window (`CPlayTimeWnd`) beside the menu isn't ported. The system data isn't written when the window closes (the port writes it with the start-up check) |
| 4 Replay | mode 0x13 `FUN_08ab55b0` / `FUN_08ab7734`: Play Replay / Convert (design strings 0xD5-0xD8, help 0xD9 + row), then the replay list (mode 0x12, `CReplayFileWnd` +0x84) | Popup at (0x8C, row x 0x13 + 0x1A), 0x80 wide (measured on the owner's PPSSPP shot); Play Replay opens Load Replay Data (`replay_files.c`, see "Saved replays" in battle.md), the replay plays at once and the popup comes back after it | Convert to Low / S. / H. Res. (a .avi movie of the replay) log "isn't ported" (the folder window is ported, see battle.md) |
| 5 Backlight | mode 8 | **Left out of the menu** (not native, see `docs/mod-features/no-backlight-item.md`) | |
| 3 Customize Music | mode 6 `FUN_08ab54e0` / `FUN_08ab6c4c`: `CBgmCustomWnd` at (4, 0x18) | Yes, see "Customize Music" below. The help line is design string 0xCE + the list's row | The game hides two windows of its own (+0x90, +0x15C) while it is open; the port doesn't draw them anyway |
| 7 Installed Data | mode 0x16 on the PSP | **Left out of the menu** (owner's choice, not native, see `docs/mod-features/no-installed-data-item.md`) | |

Which items show comes from the save: a new Battle Mode game switches words 0x67-0x6F
on except 0x6A (Customize Music) and 0x6E (Installed Data, `FUN_0895de04`), so
Change Player Name is there. A new Story Mode game starts with only Load Game (word
0x68 = 2, `FUN_0895ddd4`); the story scripts switch the others on (the menu-limit variables, `var_limit` in `scene.c`). On
the owner's Story Data `AA.CHE` (day 1) the menu has Save Game, Load Game, Sound Levels,
Backlight, Installed Data and Title Screen: no Change Player Name, as its word is 0
there. Whether PPSSPP shows the same at that point is **not checked**.

#### On-screen keyboard

Name OKE and the Notes' texts use the PSP's text-entry keyboard (`sceUtilityOsk`), which
is system software, not part of the game: the game passes a title, the text to start
from and a length (`CUtility` `FUN_08b2552c`) and takes the text back on OK
(`FUN_08b23c3c` / `FUN_08b25730`). `src/game/osk.c` stands in for it: a grid of ASCII
characters, the d-pad moves, circle types, square deletes the last character (both
bytes of a Shift-JIS one), triangle a space, Start accepts, cross cancels. The game's
own keyboard for the Notes' button tags (`CKeyOskWnd`) is ported as the game draws it.
The port also takes text typed on the PC keyboard there (Backspace deletes, Enter is OK,
Escape cancels): see `docs/mod-features/keyboard-typing.md`.

#### Two-byte text

The Notes' default texts are Shift-JIS. `src/game/font.c` draws them from
`font/gothic16.gim` as the game does (`FUN_08b15ae8`): Shift-JIS to JIS (`FUN_08b0ab28`),
the cell (`FUN_08b14f20`) row (j1 - 0x21, or j1 - 0x28 from 0x29) × 0x5E + j2 - 0x21,
through the sheet's u16 map (0 skips the glyph).

### Shop

`src/game/shop_menu.c`, from `CShopMngr` (constructor `FUN_08a72358`, `Initialize`
`FUN_08a73798`, update `FUN_08a74058`) and its select window `CShopSelectWnd`. The Shop
only buys: nothing in it sells, and buying (`FUN_08a733ac`) is the one place the game
takes money (`FUN_0889d338`).

What it reads and writes, all in the shared block saved with the Battle Data:

- Victory Points at `+0x48394` (`FUN_0889d2f8`; adding `FUN_0889d308` caps at 99999,
  spending `FUN_0889d338` stops at 0).
- The parts stock at `+0x47BBC` (`FUN_0889d288`), a word per item: 0 not offered, 1
  for sale, 2 owned. Groups: bodies `+0` (0x25), CPUs `+0x94` (8), armour `+0xB4` (12),
  additional armour `+0xE4` (8), weapons `+0x104` (0x3C), options `+0x1F4` (11),
  program chips `+0x220` (0x36), Other `+0x2F8` (0x1F). Setting one (`FUN_08919354`)
  keeps the "none" entries owned (`FUN_08919694`). OKE Configuration's lists show only
  owned parts, so a bought part is there at once.
- The menu limits at `+0x479B0` (`CMenuLimitDataBase`): words 0x5F + category switch
  the Shop's categories, 6 + n OKE Configuration's items, 0x67 + n the System Menu's.
- The map states at `+0x47F30` (`CBattleFieldStateDataBase`), a word per stage: the
  Test Program's map list (`FUN_08827c98`) offers a stage when it is 1, never 13
  (`FUN_0889ed84`).

A new Battle Mode game (`FUN_088d3d80` mode 1, `savedata_battle_mode_new`) sets the menu
limits (`FUN_0895de04`: OKE Configuration's Snapshot and the System Menu's word 3 off),
owns every part but bodies 14 (Hades) and 33 (Nidhogg), puts the Other items 0x14-0x1E
on sale (`FUN_08918d5c`) and opens stages 0-13 (`FUN_0882f65c`).

| Screen | Game | Real | Stand-in |
|---|---|---|---|
| Categories | `FUN_08a73d78`, chosen `FUN_08a74510` | Body, CPU, Armor Thickness, Additional Armor, Weapon, Option, Other (`CDesignString` 0xB0 + category; Program Chip is never offered), each shown when something in it is for sale (`FUN_08918e1c`) and its menu limit is on; `bf_menb5` / `bf_menl5`; help `CDesignString` 0x118 + id in `sd_wind0`; title "Shop" on `bf_ttl5`; the Victory Points window (`CShopMngr +0x6E4`, `FUN_0885e0c4`, the Battle screen's `CVictoryPointWnd`: 0xAA x 0x1E at (0x1E0 - 0xAA, 2), "Victory Points" and the points in number pictures with the P unit; drawn by `battle_menu_draw_vp`). With nothing for sale the Shop closes at once | The "new" marks (`bf_new00`) aren't drawn. The selected button looks about 5 px shorter than in PPSSPP (the owner's shot, 2026-12-05); it is the shared top menu, not changed here |
| Item list | `FUN_08a75b14` with `FUN_08a75360`..`FUN_08a75760`, input `FUN_08a75ca4`, window `CShopSelectWnd` (`FUN_08a74dc4`, Create `FUN_08a75148`), draw `FUN_08a7604c` | The items with stock 1 (bodies class by class, `0x08c14d80`; additional armour, weapons and options from id 1) and their prices from the tables at `0x08c8a760` (bodies), `0x08c8a7f4` (CPUs), `0x08c8a814`, `0x08c8a844`, `0x08c8a864` (weapons), `0x08c8a954`, `0x08c8a980` (Other). The window at (2, 0x18) 0xE0 x 0x8D, frame `bf_swnd5` with borders 0x1F, 0x12, 8, 8 (`FUN_08ae2b28`); 8 rows of 16 px; the cursor a solid 0xD4 x 0xC bar in colour 8 at (+8, +8 + 16 r) (`FUN_088b3d78` with no picture); names in (0, 6, 12, 12) colour 8, white (colour 0) under the cursor (`FUN_08918900`); the price in number pictures, 4 cells at +0xA4, unit P, blue digits, white under the cursor (`+0x404`, `FUN_088c4814`); the scroll bar at +0xE0, 0x8D high (`FUN_088b28d0`). Help: `CHardString` 0xB + body, 0x30 + CPU, 0x96 + additional armour, 0x4D + weapon, 0x8A + option, none for armour, the Other item's own description | The name's x: the code reads +0x1E from a window getter this reading didn't pin down, PPSSPP shows +0xB (as OKE Configuration's lists), so the port uses +0xB. The list's and the cursor's slides are ported (2026-12-13, `FUN_08a75ca4`): a step past the shown rows scrolls one row and the rows slide in from 16 px away (`+0x664`, from +-16 to 0), the cursor bar slides to its new row (`FUN_088b3f40`), both over 1/12 s; a wrap places both at once. Rows -1 to 8 are drawn shifted, dark, then white through the bar (a stencil in the game, a scissor in the port); the rows' clip rectangle is the port's guess (the rows' area). Matched by eye to the owner's PPSSPP shots of the Body and Other lists (2026-12-05) |
| Item info | per category `FUN_08a72cb4` .. `FUN_08a73208`, chosen in `FUN_08a74510` | A part (Body .. Option): the viewer `CEquipmentViewerWnd` (+0xA30, 0x80 x 0x80 at (0x1E0 - 0x80, 0x23), the part turning, `part_view.c`; a body as the design viewer's mode 5 (`FUN_088de344(1)`), framed as mode 4 but with a new design of that body, so its default greys, `FUN_088fcc14` → `FUN_089f3dd4`) and the specs window (+0x82C, `FUN_088dcb90` at (-10, 0x18 + 0x8D) 500 x 0x3E, OKE Configuration's cells, `oke_parts_draw_specs`, with no card: `FUN_088dca40(0, mode)` with modes 0, 1, 2, 3, 4 and 7). A body's numbers come from a blank card with only the body set (`FUN_089ed150`, `FUN_089ed208`): energy and output 100 %, so the OKE Weight is the body's plus its full energy's (Hades 11960 kg, as PPSSPP). A map (Other items 7 .. 0x1C): the viewer and specs hidden, the map window (+0xAB68, `FUN_0882f79c`: frame parts 0xD4-0xD8, 0x8B x 0x8B at (0x1E0 - 0x8B, 0x23)) with the map's picture (table `0x08bcf360`, the same parts as `0x08c38fc4`) at its own size centred in 0x88 x 0x88 (`FUN_0882fa04`), no name. Other items that aren't maps show nothing there | Ported 2026-12-13: the body isn't drawn while the list moves (`FUN_08a75008`: up or down held with room to move, or within 0.25 s of the last move, `+0x67C`; the frame stays, `FUN_088de34c` only turns off the model); the viewer slides in from half its width to the right while fading in when a part category opens (`FUN_08a74510` -> `FUN_088de768`), and the map window from 0x45 to the right each time it appears (`FUN_08a73208` -> `FUN_0882f950`), both over 1/12 s. The port fades the viewer's frame only (whether the game's alpha reaches the 3D model wasn't read). The body close-up's framing is OKE Configuration's (checked there); in the Shop compared by eye only (Hades, different turn) |
| Buying | `FUN_08a733ac`, message closed `FUN_08a7287c` | Circle buys at once (the game asks nothing): not enough points gives "You don't have enough Victory Points."; else the price is spent, the stock set to 2, an Other item takes effect (`FUN_08a721a8`) and "Purchased %s." is shown; closing it rebuilds the list, and an empty list goes back to the categories (which are rebuilt too). Cross goes back | The message window's layout; sounds |
| Other items | `0x08c8a570` (16 bytes: name, description, type, value), `FUN_08a721a8` | Type 2, a map: its stage's map state becomes 1, so the Test Program offers it. Type 3: a menu limit switched on (`0x10005` OKE Configuration's Snapshot, which then shows in its menu; `0x70003` the System Menu's Customize Music). **Types 0 / 1 (ported 2026-12-13):** add the value to the Story Mode's OKE card count (story block `+0x2B74`, `FUN_0889d640`) or team count (`+0x2B78`, `FUN_0889d6a8`); a new story starts with 2 cards and 4 teams, and when a lesson switches on OKE Configuration's Select OKE Card item (menu limit group 1 item 0) with the count still 2 it becomes 8 (`FUN_088e15e0`). In Story Mode the card grids (Select OKE Card `FUN_089e7020` / `FUN_089e9618`, Notes' and Software's Copy from Card, Team Formation's members) show only that many cards, the Battle sim cards numbered after them (`FUN_08b7d018`, `FUN_08ac9fd4`), and Team Formation, Battle Arena's Select Team and Mission show that many teams; the two team numbers after them get the network mark `bf_neticon` (part 0x2B3, `FUN_08acc45c`). Battle Mode keeps all 32 cards and 16 teams and never sells types 0 / 1 | A story saved by the port before this change that bought card items in the port's Shop doesn't get them back (only the 2 -> 8 rule is applied on load). Team trades' counts and the network lists still use 32 / 16. Not compared with PPSSPP. Customize Music and Snapshot are both ported (see "Customize Music" and "Snapshot") |

`--make-test-save` builds a new Battle Mode game (above) with 5000 Victory Points and,
so every category has something to buy, puts a few owned parts back on sale (CPU 7,
armour 11, additional armour 6, weapons 0x23 and 0x2C, option 10). That is the test
save's only departure from the game's new game. A Battle Data file written before the
port kept the stock (every word 0) is given a new game's stock when it is loaded.

```sh
build/pc-m32/chexa-pc --disc DIR --saves orig/shoptest --make-test-save --frames 5
C="--press 70 down --press 90 circle --press 100 down --press 110 circle --press 130 circle"   # Continue, Battle Data -> top menu
S="--press 190 down --press 215 circle"                     # -> Shop
build/pc-m32/chexa-pc --disc DIR --saves orig/shoptest --startup $C $S --shot 250 orig/shop_top.png \
    --press 250 circle --press 265 down --shot 285 orig/shop_list.png \
    --press 290 circle --shot 300 orig/shop_bought.png \
    --press 305 circle --press 315 circle --shot 325 orig/shop_no_money.png --frames 330
```

(Copy the save folder somewhere first if it should stay unbought.) The other pictures,
`shop_other.png` (a map item), `shop_weapon.png`, `shop_oke_body.png` (Nidhogg in OKE
Configuration's Body list after buying it) and `shop_stage_list.png` (the bought map
offered by the Test Program, the locked ones greyed), were taken the same way.

### Team Formation

`src/game/team_menu.c`, from `CTeamFormationMngr`: `Initialize` `FUN_08ac536c`,
`setupTopMenu` `FUN_08ac58f0`, and the modes it switches between (enter `FUN_08ac10c0`,
update `FUN_08ac1344`). Text is `CTeamFormationString` (`FUN_08ac7d54`, the table at
`0x08c8ba60`).

| Mode | Game | Real | Stand-in |
|---|---|---|---|
| 3, top menu | `FUN_08ac5d08` / `FUN_08ac6820` | Select Team, Register Member, Enter Team Name, Emblems, Transfer Team Data (text id + 4, help id + 0x33) on `bf_menb3` / `bf_menl3` / `bf_new00` (parts 10, 0xB, 0x85); the team card (`CTeamDataWnd` type 3 at (0xBE, 0x41), see "The team card" below) shows the selected team, and nothing shows without one; Register Member without a selected team gives string 0x44; Enter Team Name and Emblems need the selected team to be the player's own (`FUN_08ac4628`, status 1), else string 0x44; cross leaves. Strings 0x44-0x49 show in the help window's red (`FUN_08ac77d4` sets `FUN_088ffe94` 1: the colour 0xff5f5fff at `0x08bf1028`) | The title bands: see "Title bands" (colour 3) |
| 4, Select Team | `FUN_08ac1710` / `FUN_08ac2964`, the list `FUN_08ac0b3c` | The 16 team cards (`FUN_0889cb10`, `CCarnageHeart + 0x3AE80 + 0x3D800`, 0x340 each). Circle on an unused card makes a team (`createTeam` `FUN_08ac42f4` with `FUN_089f38a0`: status 1, the name "Team NN" from `0x08c8ba08`, owner string 0x19, the date, `+0x338` = 1000, three empty members, the default emblem: blank pixels with the palette at `0x08c83db8`) and selects it (`setSelect` `FUN_08ac452c`); installed teams (status 2/3) give string 0x1E. Square asks "Delete this team?" (0x1A) and clears the card. Title 4 "Select Team", no top menu; the list (`FUN_08acfde8`: x 0xBE, y 0x10, 0xE2 high) is a column of team cards (type 2), the cursor `lc_cur` round the card, the scroll bar (part 0x42) at the right; help 0x33 (0x3B in Story Mode, `FUN_08ac77d4`) | The selection is kept for the session only, as the game does (`CCarnageHeart + 0xD0170` isn't saved). The game bends the cards on a carousel (`FUN_08ad1948`); the port lays them flat 0x68 apart (measured on the owner's PPSSPP shot), two in view |
| 5, Register Member | `FUN_08ac5edc` / `FUN_08ac2ba4` | The team's three slots (First/Second/Third OKE, 0x16-0x18), circle picks a card, square asks "Unregister OKE?" (0x1D, `FUN_08ac854c`), triangle moves the member (Formation). Title 5 "Register Member", no top menu. The team card type 4 at (0xCD, 0xC); `CTeamFormationWnd` (`FUN_08abdb94`, draw `FUN_08abe480` / `FUN_08abe5c8`) at (0x1B6, 0x12): `bf_fmfr`, `bf_fmfr_muki`, `bf_fmlt` at (-7, -7), each member's mark (parts 0x38 + m, 0x3B + m with `bf_fmcur1` added for the slot under the cursor) on its spot, 0xB apart; `CTeamMemberCardListWnd` (`FUN_08ac86f0`) at (1, 0x66): three windows 0xA0 apart, each `bm_cwind0` with string 0x16 + m at (+0x3C, +2) (style `FUN_08aca33c`), then the member's card and number (`FUN_089e69f4`) or `bf_cao0a`-`c` ("ENTRY") at (+0, +0x11); left / right move (`FUN_08ac9828`, a fresh press wraps), the cursor `lc_cur` at (-1, +0x10), 0xA0 x 0x59. The key guide at (1, 0xCE): 0x2E "Select OKE" on an empty slot, 0x2F with Unregister and Formation on a filled one | An OKE that takes more than one spot (`FUN_089f3e90`, slot state 2 with `bf_noentry0`) isn't shown so; the members' marks don't slide when they move; the key guide's part and place are taken from the other screens' |
| 6, Select OKE Card | `FUN_08ac188c` / `FUN_08ac2dcc`, `CTeamMemberCardListWnd::regist` `FUN_08ac8144` | Title 3 "Select OKE Card". The 32 cards in `COkeCardSelectMngr`'s grid (the same manager as OKE Configuration's, at `+0x64 + 0x90`; see Select OKE Card there), help 0x3C; a blank card gives string 0x24; a new member takes the first free spot in the order at `0x08c3e228` (`FUN_08ac8eec`) | The rule check (`FUN_08891fc8`, strings 0x20-0x26) is ported (2026-12-11, [team-rules.md](team-rules.md)); its dialog's button label is a guess |
| 9, Enter Team Name | `FUN_08ac1bec` (enter), `LAB_08ac4bac` (the keyboard's end, not in the export), `FUN_08ac30e8` | The keyboard (`FUN_089f6dd4`) opens on the team's name (`+0x250`) with string 6 "Enter Team Name" above it and a limit of 12 characters (string 0x35); OK writes the name, cancel keeps it; back to the top | The keyboard is the port's stand-in for the system's (see "On-screen keyboard") |
| 10, Emblems | `FUN_08ac1d94` (enter: title 7 pushed, `CEmblemEditor` opened with its team flag `+0xC4` and the team `+0xC8`, `FUN_088ccb10`), `FUN_08ac30f0` (back to the top when it closes) | The OKE Configuration editor (see "Emblems") in its team variant: the team's emblem (`+0x10`, read `FUN_088cba88`, written back `FUN_088cb970`), the ten-tool column of `0x08be6f60` (no Placement, so Samples is the last; `FUN_088c9100` .. `FUN_088c9198`, the row's tool `FUN_088c91d8`), no OKE model beside it (`FUN_088c5848`, `FUN_088d2554`); the team window shows the new emblem | As the OKE editor's |
| 0xB, Transfer Team Data | `FUN_08ac1e38` (title 8 pushed, the teams and cards backed up `FUN_08abcf70`), `FUN_08ac3138` | From Save Data, Wireless Connection, Team Trade Folder (strings 0xC-0xE, help 0x3E-0x40) in the top menu's place, beside `CTeamDataDockInfoWnd` (`FUN_08abd3c8`: "# of Teams" / "# of OKEs", in use plus what the team under mode 0xF's cursor adds, "/" 16 or 32; in use is status not 0, `FUN_08abd300`). From Save Data and the folder need room for a team and a card (`FUN_08abd210` / `FUN_08abd238`), else the error sound; cross goes back | Wireless Connection (`CTeamFormationMngr` mode 0xD, network play) logs a line. The port also shows string 0x46 / 0x47 with the error sound. The window's place is the port's |
| 0xC, From Save Data | `FUN_08ac6318` (`CSaveMngr` exec 7 through `FUN_088b6b60` / `FUN_088b6cb0`), `FUN_08ac6aec` | A Story or Battle Data file read without loading it (`savedata_peek_start`); then mode 0xF on its teams; cancel goes back to 0xB | The game's system save list is the port's two plain menus (the kind, then the files), as Continue's (see "Save data") |
| 0xF, its teams | `FUN_08ac1f4c` (title 0xC), `FUN_08ac6db8` | The other save's 16 team cards; circle installs the one under the cursor when it has a member (`FUN_08ac4c98`) and fits: the team in the first free team card with status 2, each of its OKE cards once in the first free OKE cards with status 2, the members pointed at them (`team_trade.c`); then back to 0xB. A team that has no member or doesn't fit gives the error sound; cross goes back | The list is the Select Team list's layout |
| 0xE, Team Trade Folder | `FUN_08ac21e4`, `FUN_08ac3444` | Import (help 0x42) needs room, as From Save Data; Export (help 0x43) needs the selected team to be the player's own with a member (else the error sound); cross goes back to 0xB | The port also shows string 0x46 / 0x47 or 0x48 / 0x49 with the error sound |
| 0x10, Import | `FUN_08ac2264` / `FUN_08ac361c` (the window at `+0x4F0`, `FUN_08ad377c` ..; `CSaveMngr` type 5) | A file of the Team Data folder chosen and read; its sum (`FUN_08ab9508` over 0x5FB8 bytes) must match `+0x5FB8` and its counts the cards in it (`FUN_08abba9c`), then it is installed as From Save Data does (`FUN_08ab7b54`, status 2) | The game's file window (`FUN_08ad534c`: the files drawn as team panels, `FUN_08ad3dac`) is a plain list of the file names |
| 0x11, Export | `FUN_08ac2338` / `FUN_08ac3704` (the window at `+0x69C`) | The selected team as `CExportTeamData` (`FUN_08ab7820`): `"CETD"`, 0x1C, the OKE cards in it, how many are manual (`FUN_089ee26c`: a chip of type 9, 0x1B, 0x1C, or 5 with 0x26-0x28), the team card at `+0x30` with its members on the file's cards 0-2, the cards at `+0x370` / `+0x2230` / `+0x40F0`, the version at `+0x5FB0`, the byte sum at `+0x5FB8`; 0x5FC0 bytes, written to a new `TEAM<n>.CHE`, n the first free (`FUN_08a65374`) | The game's window lets the player pick the slot; the port always writes a new file |
| 8, Formation | mode 8 (`+0x74`, `+0x68`) | Spots are 0-8 of the grid at `0x08bd7d10` (`CFormationDataBase +0x24`), which the battle uses | The port's grid: the member moves with the d-pad (front row at the top, the team's left on the left), a taken spot is swapped |

The team card as drawn (`CTeamCardDrawer::Draw` `FUN_08acd908`, layout `FUN_08ad2c84`,
`src/game/team_card.c`), 0x115 wide: the background `bm_cat00` (types 2 / 3) or `bm_can00`
(type 4), frame 0 on the windows' sub-type 1; the number in `bf_num_l` digits (10 x 11) at
(0x28, 3) (`FUN_08acc45c`); for a team in use: `bf_thanyu` at (0x68, 0xF) on an installed
team, the grid (`bf_fmfr`, `bf_fmfr_muki`) at (0xE9, 6) with the members' marks
(`FUN_08acbad8`, types 2 / 3 only), the name in white at (0x28, 0x10), "OWNER" (`bm_fnt`)
and the owner (+0x269) at (0x4F, 0x20), "1 2 3" and the members' names at (0x7D, 0x2E),
0xC apart, the emblem at (6, 6), the members' pictures 32 x 32 on colour 1 at (6, 0x30),
0x22 apart, with `bf_cnnum` numbers (`FUN_08acbf3c`), and in Battle Mode "Battles No." with
+0x330 ("%5d") at (0x5A, 0x55) and "Rating" with +0x338 and "P" at (0xC8, 0x55) (Story Mode
shows the battles alone at (0xD7, 0x55)). The text is (0, 6, 12, 12), 0x404040 but the
name. Not ported: the shine `FUN_08accdfc` draws over a part, the "new" mark (`bf_neticon`).

The team card (`CTeamDataBase`, constructor `FUN_08ad321c`): `+0` status (0 unused, 1
the player's, 2/3 installed), `+0x10` the emblem (32 x 32 4-bit pixels and 16 palette
words, drawn from the save), `+0x250` name, `+0x269` owner, `+0x290` three
`CFormationDataBase` of 0x30 (two vectors, `+0x20` card, `+0x24` spot), `+0x320` the
date, `+0x330` / `+0x334` counters, `+0x338` 1000. They're read and written in
`savedata.c` and saved with the Battle Data.

```sh
build/pc-m32/chexa-pc --disc DIR --saves orig/teamtest --make-test-save TESTDATA --frames 1
C="--press 70 down --press 90 circle --press 100 down --press 110 circle --press 130 circle"   # Continue, Battle Data -> top menu
build/pc-m32/chexa-pc --disc DIR --saves orig/teamtest --startup $C --press 190 up \
    --press 210 circle --shot 240 orig/tf_top.png --press 250 circle \
    --shot 280 orig/tf_teams.png --press 290 circle --press 310 down --press 330 circle \
    --shot 360 orig/tf_members.png --frames 370
```

Shared pieces (`ui.c`): `CTopMenuWnd` (update `FUN_08ad7248`, input `FUN_08ad75ec`, draw
`FUN_08ad77ec`) with its `CBtnWnd` buttons (update `FUN_08896aec`, draw `FUN_08897248`,
select `FUN_088967c4`): up/down with hold repeat and wrap on a fresh press; the selected
button draws its second picture, growing over 0.1 s to 1/10 wider and 2 px taller; text
greyed when disabled. Opening a menu is the game's (2026-12-13): a `CTopMenuWnd` slides in
from half its button picture's width to the left (`FUN_08ad6f98`, distance `+0xa4` from
`FUN_08ad62b0`), a `CTopMenuWndRoot` (the Battle Mode and Story Mode top menus) from 0x78
to the left (`FUN_08ad9630`), both fading 0 -> 1 over 1/12 s; some screens open theirs by
hand the same way from half the window's width (Replay menu `FUN_0887d318`, `FUN_08af2cb0`
and its neighbours). Closing still uses the port's fade and 32 px slide over 1/6 s (the
game's close isn't read: popping the window stack only marks it inactive,
`FUN_08ae3508`). The port's own menus (the Load and install-from-save choosers) use the
same open. The title bands are the game's (see "Title bands"); the help window's place (`FUN_088ffcac` makes a full-screen window; the port puts
`sd_wind0` at the bottom), and the list windows are the
port's (the Yes/No dialog is the game's `CDialogWnd`, see "Phase 9 question"). The key guide (`FUN_08a60304`) isn't drawn on these screens yet.

Unselected `CBtnWnd` buttons draw their text in the game's colour 9 (7F7F7F), disabled or
not (`FUN_08897248`); the selected one in the style's colour (white). The port used dark
grey (303030) before.

### Button guides

`CKeyGuideWnd` (`src/game/key_guide.c`; Create `FUN_08919ec8`, SetText `FUN_0891a118`,
list `FUN_0891b438`, draw `FUN_0891a66c` / `FUN_0891b26c`) draws strings such as
"#aRotate Camera  #h#jChange Menu". Its parser (`FUN_08919940`) reads a `#`, an optional
`!` (the text greyed), an optional digit n (n buttons, else 1), the button letters
(`FUN_08919c04`: o x t s l r a d k g h j p m), then text up to the next `#`. Buttons are
`CKeyPicture` cells of `cm_btn_p.gim` (rectangles at `0x08bf6698`, 21 x 21; `m` is two
pieces). A group's buttons overlap by a third, the last drawn first at the group's
right and every other one a tenth of its height higher; buttons sit on the line's
bottom and the text is centred half a button up; the text follows with no gap. Text is
drawn twice: colour 1 (black) at (+1, +1), then AFCFEF (light blue); greyed text 1F1F1F
and colour 9. Used on the Hardware screen so far (`chexa-key-guide-test` checks the
layout).


### The OKE card's picture

The game takes it itself (`CDesignMngr` modes 0xC / 0xD: `FUN_088bce14` ->
`FUN_08a77758`, then `FUN_088bc698` / `FUN_088bc728` -> `FUN_08a775a0`) after leaving
Hardware Setup, OKE Customization or Emblems on a card in use: it fills the screen with
the card's background grey (`+0x1EB8`, 0-7, table `0x08c8aa00`), puts the viewer in its
"snapshot" camera (`FUN_088fde78` mode 3: it looks at a body bone given by the table
`0x08c7e300`, 0x30 a body, plus that row's offset, from half the row's distance, at
the overall view's angles turned by the card's `+0x1EA0` / `+0x1EA4`), draws the OKE
through the viewer's close-up viewport (0x14, -0x14, 0x1E0, 0x110), copies the screen's
middle 0x60 square halved to 48 x 48 and reduces it to 256 colours into the card.

The port (`src/game/oke_snapshot.c`, `oke_view_draw_snapshot`) does the same on the
next frame: it draws the square with its own copy of the card's model, copies it out
with `sceGuCopyImage` inside the frame's packet, and two frames later halves it and
reduces it to 256 colours by median cut. Checked 2026-12-05 against the pictures the
game stored in the test save's preset cards: same framing and size. **Not as the
game:** the game's own colour reducer (`FUN_08a37184`) isn't ported, so the 256 colours
can differ slightly. The card's zoom and move words (`+0x1EA8` on) are applied since
Snapshot is ported (see "Snapshot" below). Port-only: a card in use whose picture is still blank (made in the port
before it took pictures) gets its picture when OKE Configuration or Team Formation
opens: see `docs/mod-features/card-picture-repair.md`.

### Snapshot

The top menu's Snapshot (item 5; Battle Mode shows it once the Shop's "Snapshot" is
bought, menu limit `0x10005`) is how the player frames the card's picture above (help
string 0x28: "Create an icon of your OKE..."). It saves no picture file. It is
`CDesignMngr` mode 8: enter `FUN_088be640`, each frame `FUN_088bf2f8`, draw
`FUN_088bcdac`; `src/game/oke_menu.c` (`MODE_SNAPSHOT`) and `oke_view.c`
(`oke_snapcam_*`).

| What | Game | Port |
| --- | --- | --- |
| Entry | From the top menu on a card in use (status 1) while the viewer is still (`FUN_088bd240`), sound 0xC | The same; a card not in use gets string 0x2E as the other items |
| Screen | Top menu and card window hidden; title band "Snapshot" (`FUN_0895ef54`, colour 2); key guide +0x58 ((1, 0xCE), part 0xE0) with CDesignString 0x8A "Rotate / Move / Zoom In / Zoom Out / Change Background / Reset"; the grey as a 0x60 square at (0xC0, 0x58), the part that becomes the picture; the OKE from the snapshot camera over the whole screen (viewer still in its mode 1, so through (0x14, -0x14, 0x1E0, 0x110)); then the Snapshot window (+0x6ee0, draw `FUN_08a77008`): colour 1 at alpha 0x80 over everything round the square, a colour-0 outline (0xBF, 0x57, 0x61 x 0x61) and a cross (0xEF, 0x84, 2 x 8 and 0xEC, 0x87, 8 x 2) | The same, checked against the owner's PPSSPP shots (2026-12-05); the help line keeps the item's help (0x28) as in PPSSPP. No fade-in by the code (2026-12-13): the window is created with a fixed alpha (`FUN_08a76f08` -> `FUN_08ae27a8`, alpha `+0x20` = `DAT_08c40f34`, no parent), its vtable's activate (`FUN_08ae34fc`) only sets `+0x38`, and no time-value fade (`FUN_08805138`) is ever started on `+0x6ee0`; the outline and cross read that alpha (vtable `+0xd4`, `FUN_08ae316c`). So the port's full alpha matches the code; if PPSSPP shows a fade, it comes from elsewhere (not found) |
| Settings | The card's `+0x1EA0`: turn up/down, turn round, zoom, move x / y / z (floats), background 0-7 (default 1, `FUN_08a77378`); copied into the viewer on entry, the menu's own view kept at `+0x6ff4` and put back on leaving | `OkeSnapCam`, kept apart from the menu's turn |
| Stick | Turns the view, 0.0003 rad a frame (half the menu's; `FUN_088fde78` mode 3 sets `+0x1ab60`) | The same |
| D-pad (held) | Moves the camera 0.1 a frame along the view's right (right / left) and up (up / down): `FUN_088bd2a4` turns the step by the view's angles and adds it to `+0x18bfc..`, which `FUN_088fd7f0` adds to the eye and the look-at. Up + right: the second call still carries the first call's y, so y moves twice | The same: d-pad right moves the OKE left on screen, as in the owner's PPSSPP shot (the VFPU code that turns the step is dropped by Ghidra; the port uses its own eye's axes) |
| L / R (held) | Zoom -0.2 / +0.2 a frame on `+0x18c08`, added to the camera's distance; kept in -5 .. 50; each move axis in -5 .. 5 | The same |
| Triangle | Next background grey (`FUN_08a773f4`, 7 wraps to 0), sound 0x11 | The same |
| Square | Reset turn, zoom and move to 0, background 1 (`FUN_088fb0dc`), sound 0x11 | The same |
| Circle | Writes the settings into the card, sound 8, mode 0xC takes the picture again (`FUN_088bc698`), then the top menu | The same (`oke_snapshot_queue`) |
| Cross | Leaves without saving, sound 0xB | The same |

### Number windows and the grey popups (2026-12-31)

`CNumListWnd` (create `FUN_089e10e0`, input `FUN_089e2590`, layout `FUN_089e2b14`, draw `FUN_089e1c20`) asks for a number. The port has it in `src/game/num_wnd.c` for:

| Window | Opened by | Range | Place |
|---|---|---|---|
| Test Program, Test Time (`+0x9C`, mode 0xE, `FUN_0882a328`, `FUN_08826350`) | Test Time | 30-300 s in tens | (0x8C, title + 0x28), at least 0x50 wide |
| Test Program, seconds off the map (`+0x98`, mode 0xD, `FUN_0882a0a0`, `FUN_08826238`) | Barricade set to Off | 1-10 s | 0xC under the Barricade popup, at least as wide as it, label string 0x14 |
| Matchmaking, Match Time (`+0x70`, `FUN_08954ce0`) and seconds off the map (`+0x74`, `FUN_0894f2d4`) | the same items in its Rules | the same | the same, label 0x2B |

- **Keys:** up adds a step, down takes one away. A held key stops at an end, a fresh press there goes round to the other end. Left and right do nothing.
- **Off the map:** circle keeps the number and closes the popup too. Cross closes only this window: the Barricade popup is back, and the barricade stays Off.
  The number starts at 5 s when there was a barricade until then, else at the one set before (`FUN_08829e58`, Matchmaking `FUN_0894f0ec`).
  While the popup's cursor is on "No Barricade" the button hint "Input Off-Map Time Limit" shows at the bottom left (test string 0x38, `FUN_0882b7e8`; Matchmaking 0x78).
- **Look:** it slides in from its own width to the right and fades in, both in 1/12 s. The popup under it keeps its lit row, without the dark cursor bar.
- **The grey popups** (`CPopupMenu`, `FUN_08a6fce8`) are 15 a row + 9 high, with the rows from + 4 and the text at + 5 in its row; their places count from the title height 0x18 (`FUN_0895ef4c`).
  The port had them 1 pixel too low and 5 too short, with the text 2 pixels too far right.

- **The menus' buttons** (`CTopMenuWnd`, `FUN_08ad6634`, `FUN_08897248`): the text is at (8, 3), which is 3 pixels higher than the port had it. The cursor's button grows to the right only,
  from the button's top, with its text 1 larger, 1 to the right and 1 up. It stays dark while a popup or window has the keys. This holds for every screen with these menus.
- **The chosen button breathes** (`ui_menu_breath`): its dark picture and text have an alpha of min(1, v + 0.7), where v falls from 1 to 0 in 0.3 s and rises back in 0.3 s (`FUN_0888f870`,
  stepped by `FUN_0888fc48`). It starts with a rise from 0.3 when the menu opens. The end of `FUN_08896aec` switches it off (alpha 1) while the menu is without the keys and starts it again when
  they come back. Every button has its own, all started together, so moving the cursor doesn't restart it. The hub's buttons (`CTopMenuWndRoot`, `FUN_08898d30`) never stop. The title screen's
  menu has the same (`+0xB0`), off while its question is open (`FUN_088d7c54`).
  Compared with PPSSPP (2026-12-31): the hub, OKE Configuration, title and Map menus, 36 frames a round in both.
- **The other cursors breathe too**, on the same curve but not all in the same way (`ui_cursor_frame`, `ui_cursor_bar`, `ui_breath_at`):
  - *Frames* (`CCursorWnd` with a picture, `FUN_088b4e84`): tinted grey between 0.85 and 1, never see-through. The OKE card grid, team lists, team members, Select Match Card,
    the lesson list, the Network Play room list, wireless team exchange, and the emblem editor's places and saved emblems.
  - *Bars* (`CCursorWnd` without a picture): colour 8 with the breathing as alpha. Parts lists, Shop lists, Sound Levels, Paint Pattern, the colour windows, Public / Private. The row's
    text is white where the bar is. The colour windows and Public / Private had a frame instead of the bar; Sound Levels had a steady grey.
  - *Small list windows* (`FUN_08a6e844`, `FUN_0893ed2c`): the bar 0x3F3F3F with the breathing as alpha; on a marked row halfway between the mark and 0x3F3F3F (`FUN_08a704dc`).
  - *Pictures with the breathing as alpha*: a question's chosen button (`FUN_088c1328`; from its opening, a cursor move doesn't restart it, and it goes on under a script window),
    the script window's page mark (`FUN_088ea7bc`), the Notes button keyboard (`FUN_0891ce30`; the two key types 0xD and 0x17 in colour 2 at half), Replay Data's lists, the replay camera's boxes and
    the member room's own frame (`FUN_08abfac0`).
  - *Emblem editor* (`FUN_088d02cc`, `FUN_088d0da0`): the chosen tool's button grows by 2 pixels to each side in 0.1 s with its dark picture and icon breathing over it, steady while the
    canvas has the keys. The canvas cursor and the range box (`FUN_088c8b24`, `FUN_088c8ee0`, both `FUN_088c8d54`) are steady: a line strip that turns the colours under it round (white minus what is
    there), so over the canvas' grey edge it can hardly be seen. The game works out a breathing alpha for them and doesn't use it. The palette's box is the same strip in white. Seen the same in PPSSPP.
  - Most stay steady while a question or another window has the keys, and start again after it. The lesson list, match cards and emblem lists are never switched off.
  - Marked cells in Notes do not breathe: colour 10 at 127, cells being moved colour 5 at 64 (`FUN_088aef1c`).
  - The port's own screens (chip library, on-screen keyboard, Edit Chips' stand-in lists, the emblem editor's Custom and Import) use the frames.
  - Not ported from this reading: the league chart's cell for the match being played (`FUN_08932128`, base 0.5).
- **The Enemy / Friend popup** opens on Enemy with no row marked (`FUN_08824970`).
- **The team cards' backgrounds** have two palettes, green and red (`FUN_08b579a0`); the port had asked for a second picture, which they don't have, so the Enemy's bar was green.
  Every team list and card uses green; the Enemy's card and the second team on the Replay Data screen are red.

Compared with PPSSPP (2026-12-31): Matchmaking's window and the Test Program's (the off-map window, Test Time, the popups, Damage Settings, held and fresh keys).
The menus' text (OKE Configuration) and the green team lists are compared too. Not compared: the Replay Data screen's red team.
Not checked against the new sizes: the white popups (part 0x99: Edit Chips, Software Setup, the Network Play lobby), which keep the places they were compared at before.
In the game the first slide of Test Time starts 10 pixels nearer (the window is made for two digits); the port starts it at the full width.

## Save data

`src/game/savedata.c` (the game side) on `src/platform/savedata.c` (the
`sceUtilitySavedata*` calls). Saves go in the folder given with `--saves DIR`
(default `saves/`, gitignored), laid out like a memory stick's `PSP/SAVEDATA`: one
directory per save, named game name + save name.

| Save | Directory / file | Contents | Written with |
|---|---|---|---|
| System Data | `ULJM05698/DATA.BIN`, secure | The 0x7C bytes at `CCarnageHeart + 0x3AE00` (`FUN_0889ea98`): volumes (two 1.0 floats), options, `+0x74` Story Mode completed (`FUN_0889c400`), `+0x78` play time in seconds (`FUN_0889c418`). Defaults from `FUN_0889c0c0` | MAKEDATASECURE / WRITESECURE |
| Battle Data | `ULJM05698B/<NAME>.CHE`, normal | `"0.0.44"` without its NUL (`0x08c8b760`), the shared block (`+0x3AE80`, 0x483A0 bytes: 32 `COkeDataBase` cards of 0x1EC0, 16 team cards of 0x340 at `+0x3D800`, then the rest), the Battle Mode block (`+0x860F0`, 0x431C bytes; the player name first). 0x4C6C2 bytes in all (`FUN_08ab8114`) | MAKEDATA / WRITE |

| Team Data folder | `ULJM05698TEAM/TEAM<n>.CHE`, normal | One `CExportTeamData` (0x5FC0 bytes, Team Formation's Export; see "Team Formation"). SFO title "Team Data folder" (`0x08c3bd78`), detail "Team Cards for transfers are stored here." (`0x08c8b9b8`), icon `icon0_team.png` (`FUN_08ab82f0` type 5) | MAKEDATA / WRITE |
| Story Data | `ULJM05698S/<NAME>.CHE`, normal | The version, the shared block, then the Story Mode block (`CScenarioModeDataBase`, `+0x83570`, 0x2B80 bytes; see [story.md](story.md)). 0x4AF26 bytes in all. Detail line: the step's progress title ("Progress :Chapter 2", `FUN_08a69b74`) | MAKEDATA / WRITE |

| Replay Data | `ULJM05698REPLAY<n>/REPL<n>.CHE`, normal | The game's: its `CReplayCenter` (kind 3, 0x46690 bytes). The port's: its own replay record (`replay.h`, any size up to 2 MiB). Folder number at the shared block's `+0x481EC`. SFO title "Replay Data folder" (`0x08c3bde4`), detail "Replay Data is stored here." (`0x08c3b9ac`), icon `icon0_replay.png`. The port makes an empty folder with a MAKEDATA that names no file (PARAM.SFO and icon only; not checked on a PSP) | MAKEDATA / WRITE, ERASE to delete |

The other kinds (the tutorial block `T`, replays `R`, `MATCH`; names from `0x08c858f8`)
aren't ported. All share the param setup of `CUtility`
(`FUN_08b25354`, `FUN_08b24da4`, `FUN_08b25090`): game name `ULJM05698`, key `CHEXA`,
SFO title "CARNAGE HEART EXA", the save's title and detail from
`CSystemMngr::GetSaveGameDataName` (`FUN_08ab82f0`: "System Data" with the play time
and Story Mode line; "Battle Data" with "Player Name:" and the name), the icon
`parts/icon/icon0_<kind>.png` from the pack (`0x08c858d4`). These are read from your
EBOOT and the pack at run time.

The sequences are `CSaveMngr`'s (`UpdateUT` `FUN_08a65b54`, result tables at
`0x08c89d98`), one utility call per frame:

- **Start-up check** (entrance state 0, `CSystemMngr` mode 0x17, `CSaveMngr` type 4
  exec 3): state 0x16 FILES on `ULJM05698`; found → 0x17 READSECURE `DATA.BIN` into
  the system block; RW_NO_DATA → 0x18 the space check, then the create path of type 4
  exec 4 (0x20 FILES, 0x21 GETSIZE, 0x22 MAKEDATASECURE, or WRITESECURE when the file
  is there). The game's message dialogs on errors (no memory stick, broken data) are
  logged instead, and it goes on with the defaults. State 0x51 between 0x18 and the
  create path isn't traced: the port creates without asking.
- **Game data list** (`FUN_08a672f8`, `UpdateSelectFileList` `FUN_08a676f0`;
  `src/game/save_files.c`): FILES on `ULJM05698S` or `ULJM05698B`, normal files, up
  to 0x400 (the FILES buffer); the ones of five characters or more ending in `.CHE`
  (`FUN_08a641dc`); a size other than the kind's (0x4AF26 / 0x4C6C2, `FUN_08ab8114`
  type 3) marks the entry broken (`+0x30`). Every save is a file of its own, so a
  kind has as many saves as there are files. When saving (exec 1) the list ends with
  a New Data entry (type 1, label "New Data" `0x08c857c8`) while it has fewer than
  0x400. Four rows show (`min(count, 4)`), 0x33 apart, and the list scrolls under
  them. New Data opens the keyboard on "NEWDATA" (`FUN_08a62160`: "Enter data name.",
  8 characters); a file chosen to save over asks first (`FUN_08a62cac` 0xD). The
  name rule is the game's help line (`0x08c3adc4`): A-Z and 0-9, not starting with
  ICON, PIC or SND. Continue, the System Menu's Save Game and the Story saves use
  it; `chexa-savedata-test` saves five named files, lists them all with New Data
  after them, and loads one back.
- **Load** (state 0x2B): READSECURE of the file, then as the load in `0x088b7590`:
  skip the version (`FUN_08ab8604` compares it, a mismatch is only logged), copy the
  shared block and the mode's block (Story Mode or Battle Mode).
- **Save** (`BeginDataSave` `FUN_08a63290`): FILES, GETSIZE, then MAKEDATA when the
  directory is new (`+0x50` = 0) else WRITE, of the buffer `FUN_08abb680` builds.

Stand-ins: Continue's kinds of save (`CSystemMngr` mode 4) are a plain menu, Story
Data and Battle Data (names from the EBOOT); the file list's window, rows and cursor,
the date line's order (`"     %02d:%02d %02d/%02d/%04d"` filled hour, minute,
month, day, year), the overwrite questions' wording ("Overwrite this data?", "Data
with the same name exists. Overwrite?") and the other texts are the port's; Team
Formation's From Save Data still uses a plain menu of up to 12 files; a
new game's shared block has the cards, teams and the words `FUN_0889c92c`,
`FUN_0889c420` and `FUN_0889c51c` set, but the sub-blocks after the team cards whose
constructors aren't ported (rankings, matches) start zeroed; Battle Mode's new game then
sets the menu limits, the parts stock and the map states (see Shop). Data loaded from
a save is kept and written back byte for byte.

The platform side follows the system's behaviour for the modes the game uses (FILES,
READ(SECURE), MAKEDATA(SECURE), WRITE(SECURE), GETSIZE) and the others (AUTOLOAD/SAVE,
LOAD/SAVE, LISTLOAD/LISTSAVE, LIST, SIZES, ERASE, DELETE, DELETEDATA), with their
error codes (RW_NO_DATA 0x80110327 for a missing save, RW_FILE_NOT_FOUND 0x80110329
for a missing file). It writes a PARAM.SFO in the system's format, with
`SAVEDATA_FILE_LIST` naming the secure files so FILES can tell them apart. Nothing is
encrypted: a PSP's secure files (`DATA.BIN`) are encrypted with the game key, so
those don't carry over; Battle Data `.CHE` files are plain on the PSP too.

To try it with robots in the card list, write a test save and load it with Continue:

```sh
build/pc-m32/chexa-pc --disc DIR --make-test-save           # saves/ULJM05698B/TESTDATA.CHE
build/pc-m32/chexa-pc --disc DIR --startup --press 70 down --press 90 circle --press 100 down \
    --press 110 circle --press 130 circle --shot 205 orig/sv_mode.png --frames 210   # Continue, Battle Data, load it
```

`--make-test-save [NAME]` builds a new game's blocks, puts the two simulation OKEs and
the leaders of the first ten arena teams (their records read from the pack, named
after the team) in cards 1-12, makes two team cards as `createTeam` makes them
("Team 01" with cards 3-5, "Team 02" with cards 1-2; names from `0x08c8ba08`, the
owner string 0x19, members on spots 4, 3, 5), sets the player name "TESTER", gives it
5000 Victory Points and a few parts for sale (see Shop) and saves it as
`NAME.CHE` (default `TESTDATA`) through the same save path. Nothing of it is in the
repository: it's built from your game files when you run it. `tests/savedata_test.c`
checks the whole path without the game files.

Walk-through (the screenshots were taken this way, into `orig/`):

```sh
B="--press 70 circle --press 90 down --press 110 circle --press 130 circle"  # -> top menu
build/pc-m32/chexa-pc --disc DIR --startup $B --shot 170 orig/bm_top.png \
    --press 180 circle --shot 210 orig/bm_select.png --press 220 circle \
    --shot 260 orig/bm_test.png --frames 270
```

## Sound

### The files

| Files | Format | Played |
|---|---|---|
| `sound/sound_se_tbl.bin` (file set "boot") | the SE table, 243 rows of 0x38 bytes | yes (read at start-up) |
| `sound/se/seset_00sys`, `_01bat`, `_02adv` `.phd` / `.pbd` (loose in the pack, also in "gamecommon" / "battle_se") | libsnd banks: a "PPHD" header with programs, tones and samples; the `.pbd` holds PSX-style 4-bit ADPCM ("VAG") at 22050 or 44100 Hz | system and battle banks yes, `_02adv` (story scenes) isn't loaded |
| `sound/se/at3se/NNN.at3` (pack) | ATRAC3plus, mono, 44100 Hz (RIFF WAVE, format 0xFFFE with the ATRAC3plus GUID) | not yet (the decoder is there, the effect path isn't) |
| `USRDIR/sound/bgm/bgm01..54.at3` | ATRAC3plus, stereo, 44100 Hz, about 64 kbit/s, with an `smpl` loop | yes, with libavcodec (see "Music") |
| `sound/sound_bgm_tbl.bin` (file set "boot") | the BGM table, 55 rows of 0x34 bytes | yes |
| `voice/*.at3` (voice.dat), `PSP_GAME/SND0.AT3` | ATRAC3plus | no |

None of the files is plain ATRAC3. The loose pack entries with a stored size of 0 are
kept as is, not ARZ-packed (`pack_read`, `tools/chexa_pack.py`).

### How the game plays an effect

`CSoundDriver::initLibrary` (FUN_08b2d01c) reserves the output channel
(`sceAudioOutput2Reserve(0x200)`) and starts the Sony sound library with 32 voices and
a grain of 0x200 samples (FUN_08b6b8f4 → FUN_08b7a70c: `__sceSasInit` at 44100 Hz,
every voice at pitch 0x1000, simple ADSR 0x000F / 0x5FC0, volume 0). Its thread mixes
a grain with `__sceSasCore` (FUN_08b6ed28) and sends it to the channel.

`CSound::SEPlay` (FUN_08b36b6c, 205 calls with a constant number) looks the number up
in the SE table (FUN_08b27574), works out the delay (FUN_08b37004) and the pan
(FUN_08b37074), checks the repeat guard (FUN_08b28168), then plays either the
ATRAC3plus file of the row (FUN_08b289d0) or the bank program (FUN_08b28664 → the
library's voice start FUN_08b6fc8c). Battle effects go through FUN_08b36cac, which
first works out the volume and pan from the camera (`CSound::seCalc3DVolume`,
FUN_08b37174).

The SE table row:

| Offset | Field |
|---|---|
| +0x00 | name (`SE_SYS_009`, `SE_BTL_041`, `SE_SCN_100`) |
| +0x10 | bank: 0 system, 1 battle, 2 story scenes |
| +0x12 | program in the bank |
| +0x14 | `at3se` file number, 0 for none |
| +0x16 | category: 2 system, 3 battle, 4 scene |
| +0x18 | volume (float) |
| +0x20 / +0x24 | pan and its random spread |
| +0x28 / +0x2C | the 3D fall-off per unit and the full-volume radius |
| +0x30 | a repeat restarts the effect rather than being dropped |
| +0x32 | the repeat guard, in units of two vblanks |
| +0x34 / +0x36 | delay and its random spread, in frames |

The bank (`.phd`): the "PPPG" chunk holds 128 program offsets from the start of the
file (-1 for none), each program a count, three unused words and that many tone
numbers; "PPTN" tones of 0x60 bytes (+0x00 sample, +0x20 volume with 0x1000 full,
+0x24 pan with 0x40 centred, +0x30 root key, +0x50 / +0x54 the ADSR register words);
"PPVA" samples of 16 bytes (offset in the `.pbd`, sample rate, size).

### The port

- `src/platform/sas.c`: `__sceSas*` written from the hardware's behaviour: 32 voices of
  ADPCM at a pitch (0x1000 = 44100 Hz), SPU-style ADSR envelopes, left and right
  volumes, mixed a grain at a time. Reverb, noise and PCM voices are accepted and
  ignored.
- `src/platform/audio.c`: `sceAudio*` on SDL3: each channel is an SDL audio stream on
  one 44100 Hz 16-bit stereo device; the blocking calls wait while the channel holds
  more than 2646 samples (60 ms) or two buffers, whichever is more. The game feeds four
  channels from four threads at once (the SRC channel and 7, 6 with 512-sample buffers,
  5 with 2048), so each channel converts its buffer in its own scratch; a single shared
  one let the threads write over each other's samples. `--perf` prints the underruns
  (a channel fed in the last quarter second that came up short when the device pulled,
  from SDL's stream callback). With `--mute`, or with no device, the calls keep the timing
  only. The device opens at start-up and the log names the SDL driver, the drivers
  built in and the device (`--audio-driver NAME` chooses the driver, `--tone` plays a
  test tone). Under WSL2 the driver is `pulseaudio` on WSLg's "RDP Sink". The 32-bit
  SDL3 from `tools/setup_pc_deps.sh` used to be built without any audio driver but
  `disk` and `dummy`, so nothing was heard; it now has PulseAudio, loaded at run time
  from the i386 `libpulse0` in `.deps`. That library finds its private
  `libpulsecommon-17.0.so` only along its own RUNPATH, a system path, so `audio.c`
  loads that one from the sysroot first (`PCPORT_I386_LIBDIR`).
- `src/game/sound.c`: the SE table, the banks, the voices and the sound thread, set up
  at step 15 of `CApplication::Init`. The pitch is the sample's rate against
  44100 Hz, moved by the tone's root key against key 0x3C (`FUN_08b6cf24`, since
  2026-12-27; nine effects have another root key); the category volumes and the system data's volume settings aren't applied.
  `CHEXA_SOUND_TRACE=1` logs every effect played. `chexa-sound-test` (CTest
  `sound_effects`) plays effects offline and checks that each one sounds and then
  ends; `--wav DIR` writes them out to listen to (keep those in `orig/`).

### Which effects play

| Effect | Number | Where |
|---|---|---|
| cursor | 9 (`SE_SYS_009`) | every menu cursor, list, grid and yes/no question |
| decide | 0xC | circle on a menu or list item; Story Mode on the mode menu |
| cancel | 0xB | cross; "no" in a question; closing the Shop's message |
| OK | 0xD | "yes" in a question; a purchase in the Shop |
| error | 0xF | not enough Victory Points; a locked stage |
| start | 10 | Battle Mode on the mode menu (FUN_088d5510) |

Missing on these screens: 8, 0xE, 0x10, 0x11 and the single uses of 2 and 4 (screens
or cases not ported yet, such as the system menus); the four system effects that are
ATRAC3plus files (`SE_SYS_002`..`005`, at3se 252..255) and every `SE_SCN_*` effect of the
story scenes. See "Battle sounds" in `docs/battle.md` for the battle.

#### Customize Music

`CBgmCustomWnd` (`src/product/bgmcustomwnd.cpp`; ctor `FUN_08887bf4`, Create
`FUN_08887e2c`, input `FUN_08888af8`, draw `FUN_08888310` / `FUN_0888a328` /
`FUN_0888ad48` / `FUN_0888b6f8`, key guide `FUN_0888c358`), the System Menu's item 3
(mode 6). Help string 0xCA says it is only in Battle Mode; a new Battle Mode game has
its menu limit (0x6A) off and the Shop sells it (Other item 0x1D). Code:
`src/game/bgm_custom.c`, the lists in `music.c`.

| Part | Game | Ported | Not ported / port's |
|---|---|---|---|
| The lists (left) | Sound Levels' frame (part 0x9D, borders 12) at (0x90, 0x53), 0x109 x 0x3D; rows 0x11 apart: Battle Mode, OKE Configuration, battles (pictures 0x4B / 0x4D / 0x4F, lit 0x4C / 0x4E / 0x50, at (+0xE, +7)); what each plays at (+0x5A, +7): "No Music" (design string 0x101), the one track's title, or "Repeat / Shuffle / Random Play (%d Songs)" (0x102-0x104 by the list's format); text (0, 7, 12, 11), colour 8, white on the cursor's row; the cursor bar (+8, +6 + 0x11 row) 0xFD x 0xD, colour 8, colour 9 while the tracks are open | Yes; the pane slides in 50 px over 1/12 s (`DAT_08bdc558`) | Ported 2026-12-13 (`FUN_08888af8`): the bar slides to its new row over 1/12 s (`FUN_088b3f40`; a wrap places it at once), its colour cross-fades 8 <-> 9 over 1/18 s when the pane changes (`FUN_088b40ac`, the bar's time / 1.5), and the white text is drawn through a scissor on the bar (the game's stencil). The bar's breathing is ported (2026-12-13): the bar's draw (`FUN_088b4e84`) multiplies its alpha by its `+0x114` value (`FUN_0888f870`), switched on for the pane taking input and off for the other by `FUN_088b4284`. On, it loops (`FUN_0888fc48`): a fall from 1 to 0 over 0.3 s on the e^-4 ease, a rise from 0 to 1 over 0.3 s on a half sine, the value being min(1, that + 0.7); so the bar's alpha goes 1 -> 0.7 -> 1 every 0.6 s. It is 1 while a script window is up. Not compared with PPSSPP |
| Input on the lists | Up / down (hold repeats, a fresh press past either end wraps), sound 9; circle opens the list's tracks with a working copy of its ticks (sound 0xC); triangle, with 2 tracks or more in the list, changes the format Repeat -> Shuffle -> Random -> Repeat (`FUN_0888c88c` / `c970` / `ca54`) and rebuilds the list (sound 0x10); cross closes (sound 0xB) | Yes | |
| The tracks (right) | Frame part 0x9D at (0x10D, 0x18), 0xBB x 0xCC; the BGM table's rows 1-0x36 that have a file (`FUN_08b351c0` / `FUN_08b35234`; 50 on the owner's disc), 12 at a time 0x10 apart; a ticked track on a bar of colour 10 (+8, +6) 0xAF x 0xD; titles at (+0x11, +7); the scroll bar (part 0x42) at the frame's right, 0xCC high | Yes; the pane slides in as the left | Ported 2026-12-13: the rows slide 17 px over 1/12 s when the list scrolls (`+0x564`, `DAT_08bdc54c`; not on a wrap), the cursor bar (`+0x3FC`, colour 9 while the lists take input, 8 here) slides between rows, and the white titles are drawn through it. The rows' clip rectangle is the port's guess |
| Input on the tracks | Up / down as on the lists, the list scrolling with the cursor; triangle ticks / unticks the cursor's track (sound 0xC / 0xE); square plays it (`FUN_0888c648(row, 0, 1)`, sound 0xC); circle keeps the ticks: they go into the save (`FUN_0889cfe0` / `d0c0` / `d1a0`), the list is rebuilt, and for the Battle Mode list the music fades out over 0.2 s (`FUN_0888c7cc`); with **none or one** ticked only the cursor's track is kept and the format goes back to Repeat (checked in the machine code, 0x088891cc); cross throws the changes away (sound 0xB). Either way the Battle Mode list plays again (`FUN_0888d2ac`) | Yes | |
| The key guide | (1, 0xCE): on the lists "Change Play Format" (0xFD / 0xFE / 0xFC by the format) when the list has 2 tracks or more, else none; on the tracks "Select Music" (0xFF) or "Remove Selected Music" (0x100) with "Play Music" | Yes | |

The choices are the Battle Mode save's BGM Player settings ("Music" below), so Save Game
keeps them. `chexa-bgm-custom-test` (CTest `bgm_custom`, needs the disc) drives the
window and checks the save and the lists. There is no PPSSPP screenshot of this screen
yet: the layout is from the code only.

### Music

The ATRAC3plus decoder is the system **libavcodec** (FFmpeg's reverse-engineered
`atrac3plus` decoder, **LGPL-2.1-or-later**), linked dynamically. Sony's own library
can't be used. For the 32-bit build, `tools/setup_pc_deps.sh --libavcodec` (or
`--libavcodec-only` on top of an existing `.deps`) fetches Ubuntu's i386 `libavcodec`
and the libraries it loads (about 100 packages, 60 MB) into `.deps/sysroot`, all
but libc, which stays the system's; CMake finds it and defines `CHEXA_HAVE_LIBAVCODEC`
(`-DCHEXA_LIBAVCODEC=OFF` leaves it out). Without it the port builds and runs as
before, with effects only. A 64-bit build would use the system's own `libavcodec`.

**The decoder (`src/platform/atrac.c`).** `sceAtrac*` on libavcodec, for the case
where the caller hands over the whole file: then the remaining-frame count is -1 and
the game never streams (its CSoundPlayerAT3 handles that case: FUN_08b2dfa8 returns at
once). The RIFF `fmt ` chunk gives the channels, rate and frame size (0x178 bytes for
the music), `fact` the sample count and the decoder samples before the first one
played (3217 in `bgm01`), `smpl` the loop in decoder positions. A call decodes one
frame of 2048 samples; at the loop end it starts again at the loop start, priming the
decoder with the frame before so that the join is seamless.

**The player (`src/game/music.c`).** CSoundDriver::strInit (FUN_08b2d82c) calls
`sceAtracReinit(0, 3)` and sets up three players (CSoundPlayerSTR), each on its own
channel. CSoundPlayerAT3 sets the file up (FUN_08b2dbf0: SetDataAndGetID,
GetSoundSample, SetLoopNum -1 when the file has a loop, GetRemainFrame), decodes into a
ring of 0x1800 stereo samples until a grain of 0x200 is ready (FUN_08b2ddbc), and sends
a grain at a time with `sceAudioOutputPannedBlocking` (FUN_08b2e120), padding the end
with silence (FUN_08b2e0a8). The port runs one player on its own thread
(`SOUND_STRThread`) and reads the whole file (about 450 KB) when a track starts,
where the game reads it in pieces. A new track fades the old one out over half a
second; the game's own fades, the system data's BGM volume and the second and third
players (voices) aren't ported.

**The BGM table** (`sound/sound_bgm_tbl.bin`, TblBGMOpen FUN_08b27638): rows of 0x34
bytes, the title at +0x00 ("THE DAWN"), the name at +0x20 (`BGM_36`), the file number
at +0x30 (`sound/bgm/bgm%02d.at3`, -1 for none) and the volume at +0x32 (0-100, a 0-1
factor for the player, FUN_08b35410). CSound::BGMPlay (FUN_08b34de8) takes a row,
the picker that asked (kept at +0x11d9c, FUN_08b35400 reads it) and the loop flag.

**Which track plays** (CBgmPlayer):

| Where | Picker | Track |
|---|---|---|
| the title (top menu, FUN_088d4624) | FUN_0888c718, kind 0 | row 0x24 "THE DAWN" (`bgm35.at3`) |
| Battle Mode's screens | FUN_0888d2ac, kind 1 | the next track of the menu list |
| a battle | FUN_0888dfb0, kind 3 (from the battle scene FUN_088754d8, unless the battle names its own track, FUN_08b34e88) | the next track of the battle list |
| Software Setup (CSoftDesignFlow FUN_08a789fc) | FUN_0888d9d4, kind 2 | the next track of the OKE Configuration list (Story Mode: row 0x11); Battle Mode's list again when it closes |

A picker does nothing while its kind is already playing, so the music carries on
across Battle Mode's screens. The lists come from the save's BGM Player settings
(`CGameCommonDataBase`): three flag arrays of 99 words (+0x44E98 menus, +0x45024
designer, +0x451B0 battles: the rows ticked) and a mode each (+0x4533C..: 0 in order,
1 shuffled again after the last track, 2 at random). A new game ticks row 20
("Scoffing Crucifix(CHP)") for the menus, 17 for the designer and 21 ("Code Breaker")
for battles. FUN_088d3d80 builds the lists when a mode starts (FUN_0888cbd4 /
FUN_0888cd8c / FUN_0888cf44, shuffling in mode 1). In Story Mode the pickers choose by
story progress instead; that isn't ported.

The lists are chosen on the System Menu's Customize Music (below).

`chexa-sound-test --music` (CTest `music_decode`) decodes `bgm01` and `bgm36` through the
imports, checks the sample count against the file and that the loop wraps without a
gap; `--wav DIR` writes their first ten seconds. It reports "skipped" without
libavcodec.

## GIM notes

The image and palette blocks start with a 48-byte header: format at +4, order at +6
(1 = swizzled), width and height at +8 / +0xA, bits per pixel at +0xC, pitch
alignment at +0xE, the level/frame offset table at +0x18, the pixels at +0x1C to
+0x20, the level count at +0x2A and the frame count at +0x2E. All offsets are from the
header. The texture width given to the GE is the row pitch in pixels, and the texture
size is rounded up to a power of two.

## Checking with screenshots

`--shot N FILE` saves displayed frame N, and `--press N BUTTON` holds a button for four
frames from frame N:

```sh
build/pc-m32/chexa-pc --disc DIR --startup --skip-movie --frames 150 --shot 2 orig/logo.png \
    --shot 60 orig/title.png --press 70 circle --shot 100 orig/menu2.png \
    --press 110 down --shot 120 orig/menu2_battle.png
```

Frame 2 is the logo frame (black), frame 4 onwards is the title. Without `--skip-movie`
each movie picture is a displayed frame too: the 1184 pictures follow the first frame
or two (frame 80 is the Natsume logo, 1180 the title card) and the title comes after
them, unless a button stops it:

```sh
build/pc-m32/chexa-pc --disc DIR --startup --frames 1260 --shot 80 orig/movie_logo.png \
    --shot 600 orig/movie_600.png --shot 1250 orig/after_movie.png
build/pc-m32/chexa-pc --disc DIR --startup --press 40 circle --frames 80 --shot 60 orig/skipped.png
``` The keyboard and gamepads play
the pad (arrows, Z = circle, X = cross by default): see `docs/controls.md`, or run
`chexa-pc --controls`.

## Next

- The ending movie (`movie/ending.pmf`, the same player with skip mode 0) once Story
  Mode's end is ported; the player's overlay picture (`FUN_08b1bffc`).
- The System Menu's Installed Data item, Replay's movie conversions, and `CSaveMngr`'s message dialogs (Replay Data's are drawn, see "Saved replays" in battle.md) (the menu, Save Game, Change Player Name
  and Title Screen are in, see "System Menu").
- The phases after the menus: 0xC (new story game), 6 for network play, 10 (attract
  after 65 s idle). Phase 7 (the player-name keyboard) is in.
- Shift-JIS text is drawn (see "Two-byte text"); the game's wrapping of long help lines.
- OKE Configuration: Software Setup's number pad and the note templates.
- Voices and the ATRAC3plus effects (the decoder is in, their players aren't); the remaining
  menu effects.
