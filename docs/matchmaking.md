# Matchmaking

Battle Mode > Battle > **Matchmaking** (the fourth item of CBattleSelectMngr's menu; Story
Mode leaves it out). This file lists every screen the game's Matchmaking has, what the port
shows for each, and where in the EBOOT each piece comes from. Addresses are the Ghidra
export's (`FUN_...`); the port reads all text from the EBOOT at run time.

## What Matchmaking is (verified)

It is **not network play**. It is an offline organiser for tournaments and leagues between
the player's teams:

1. make a **Match Card** (up to 16, stored in the Battle Mode save block),
2. set its **Rules** (match type, time, map, damage, win condition, and limits on OKEs,
   weapons, CPUs, chips and team size),
3. **Select Team**: enter up to 16 teams,
4. **View Match Chart**: the tournament tree or league table, which can be shuffled,
5. **Change Match Name**,
6. **Transfer Match Data**: save a card to / load one from the memory stick,
7. **Start Match**: the battles run one after another between the entered teams
   (computer against computer), with a ranking at the end.

Checked from the game's strings (CMatchMakeString, table `0x08c81d10`, 0xCA entries: for
example help 0x89 "Select the type of match. You can select a tournament match or league
match.") and from the code below. The only link to wireless play is string 0xC2 "Can't use
during wireless play.", which greys out Change Match Name and Transfer while the PSP is in
an ad hoc session (`FUN_089d297c`). The port has no wireless play, so those items are
never greyed for that reason.

## The classes

| Class | Address | Job |
| --- | --- | --- |
| CMatchMakeFlow | ctor `FUN_08947690`, impl `FUN_08947a4c` | runs CMatchMakeMngr, then CMatchMakeProgressMngr, then the battles |
| CMatchMakeMngr | ctor `FUN_089510a0`, Initialize `FUN_089516cc`, mode switch `FUN_0894bdec` | every menu screen below |
| CMatchMakeProgressMngr | `FUN_089597cc` | Start Match: league / tournament windows, ranking, the battle loop |
| CMatchMakeString | GetString `FUN_0895af20` | the 0xCA strings |
| CMatchMakeDataBase | ctor `FUN_08945aac`, new card `FUN_089467cc` | one Match Card |
| CMatchCardWnd | draw `FUN_0894412c` | the card picture with its rules |
| CMatchFileWnd | ctor `FUN_0895afd0`, Create `FUN_0895bfc0` | Import / Export / Export Results |

## Save data (verified)

The Battle Mode block (CCarnageHeart + 0x860F0) holds 16 Match Cards of 0x394 bytes at
+0x8F0 (`FUN_0889d7ec`) and the selected card's index at +0x4230 (-1 none, `FUN_0889d8ec`).
A card:

| Offset | What |
| --- | --- |
| +0x000 | status: 0 unused, 1 the player's, 3 installed from another player (`FUN_089eea18`) |
| +0x004 | name, "Match 01".. for a new card (`FUN_08950890`, table `0x08c81cc0`), up to 12 characters |
| +0x020 | number of entered teams |
| +0x024 | 16 entries of 0x1C: +0 the team's index, ... (CMatchMakeTeamDataBase) |
| +0x1E4 | 16 words: the battle order (shuffled by View Match Chart) |
| +0x224 | match type: 0 Tournament, 1 Half-League, 2 Full-League |
| +0x228 | the rules (CRegulationDataBase, `FUN_08a40d10`): a CBattleParam (0x34 bytes: +0 win condition 0-3, +4 map size 180/360/540 m, +8 time 30-300 s (new card 30), +0xC off-map time limit 1-10 s, +0x10 barricade 0-2, +0x18 four damage switches), then allowed flags: 0x25 OKE types at +0x34, 0x3C weapons at +0x59, 0xB options at +0x95, 8 CPUs at +0xA0, 0x36 chips at +0xA8; +0xE0 OKEs per team (3) |
| +0x310 | 25 words: the maps allowed (random choice among them) |
| +0x374 | Fixed Random Number Mode; +0x378 its seed |
| +0x38C | 1: a rated card (Export Results; against installed teams only its own teams' ratings change) |
| +0x390 | matches finished on this card (Start Match's Finish adds one) |

The port's save layer already keeps this block byte for byte, so cards made in the port
are in the Battle Data save.

## The screens (CMatchMakeMngr modes)

Mode numbers are the game's (`FUN_0894bdec` update, the begin functions `FUN_0894c10c`..
`FUN_0894d738`). Every menu item is shown only while its menu-limit word is on
(CMenuLimitDataBase word 0x35 + id, `FUN_0895e6e4`; a new Battle Mode game turns them all on).

| Mode | Screen | Game | Port |
| --- | --- | --- | --- |
| 2 | **Top menu** (title "Matchmaking"): Select Match Card, Rules, Select Team, View Match Chart, Change Match Name, Transfer Match Data, Start Match; help 0x81 + item | `FUN_08951b5c`, input `FUN_08955aac`, greying `FUN_08955d78` | ported |
| 3 | **Select Match Card**: the 16 cards; circle picks (an unused slot makes a new card), square deletes | window +0x64, input `FUN_0894d88c` | ported |
| 4 / 5 | "Delete the Match Card?" (0x5C), or 0x5D for an installed card | Yes/No +0xA0 | ported |
| 6 | **Rules** menu: Limited, Match, Match Time, Map, Damage Settings, Conditions; help 0x88 + item | `FUN_08951f70`, input `FUN_0894dd3c` | ported |
| 7 | **Limited** menu: OKE Limit, Weapon Limit, Team Limit, CPU Limit, Chip Limit; help 0x8E + item | `FUN_08952384`, input `FUN_0894df5c` | ported |
| 8 | OKE Limit: a list of the 37 OKE types, each allowed or banned | popup +0x6C[0] | ported |
| 9 | Weapon Limit: weapons 1-0x3B then options 1-10 | popup +0x6C[1] | ported |
| 0xA | Team Limit: Up to 3 OKEs / Up to 2 OKEs / 1 OKE | popup +0x6C[2] | ported |
| 0xB | CPU Limit: the 8 CPUs | popup +0x6C[3] | ported |
| 0xC | Chip Limit: chips 1-0x35 | popup +0x6C[4] | ported |
| 0xD | Match: Tournament / Half-League / Full-League | popup +0x6C[5] | ported |
| 0xE | Match Time: a number box (30-300 s) | +0x70 | ported |
| 0xF | **Map** menu: Select Map, Map Size, Barricade; help 0x96 + item | `FUN_08952798` | ported |
| 0x10 | Select Map: the map pictures, several can be picked (a random one is used per battle) | CStageSelectWnd +0x7C | ported (see gaps) |
| 0x11 | Map Size: 180 / 360 / 540 m | popup +0x6C[6] | ported |
| 0x12 / 0x13 | Barricade: No / Normal / Damaging; No opens the off-map time limit (1-10 s; 5 when there was a barricade until then). Both number boxes: "Number windows" in [screens.md](screens.md) | popup +0x6C[7], number box +0x74 | ported |
| 0x14 | Damage Settings: Knock Down, Weapon Dam., Armor Dam., Obst. Dam. on / off | window +0x78 | ported |
| 0x15 | Conditions: Durability Left %, Remaining OKEs, OKEs & Durability, Defeat Leader | popup +0x6C[8] | ported |
| 0x16 | **Select Team**: the team cards; circle enters / unregisters a team (up to 16) | +0x68, `FUN_0894b92c` | ported |
| 0x17 | **View Match Chart**: the tournament tree (+0x84) or league table (+0x80); square shuffles, triangle switches Fixed Random Number Mode | `FUN_0894cebc`, input `FUN_0894f618` | ported (simplified drawing) |
| 0x18 | "Fix the random number each match?" (0x5F) / "Cancel fixing the random number?" (0x60) | Yes/No +0xA0 | ported |
| 0x19 | **Change Match Name**: the keyboard, up to 12 characters (help 0x85) | +0x98 / +0x9C | ported (the port's keyboard) |
| 0x1A | **Transfer Match Data** menu: Import, Export, Export Results | `FUN_08953bb0`, input `FUN_0894fe6c` | menu ported |
| 0x1B-0x1D | the memory stick file lists for Import / Export / Export Results | CMatchFileWnd +0x88/+0x8C/+0x90 | **ported** (2026-12-11, `match_export.c`, the list is `save_files.c`): see "Transfer Match Data" below |
| 0x1E | "Start battle?" (0x59) | Yes/No +0xA0 | ported |
| 0x20 | a message (0x62, 0xC3, 0x5E, ...) | +0xA4 | ported |

### Start Match (CMatchMakeProgressMngr), ported 2026-12-12

After "Start battle?" the flow (CMatchMakeFlow, modes 3-0xB) hands over to
CMatchMakeProgressMngr (ctor `FUN_089597cc`). Port: `match_schedule.c` (the battle
order), `match_progress.c` (the match: kept records, each battle's set-up, the rating)
and the screens in `matchmake.c`; `battle_menu.c` builds and starts each battle.

**The flow** (from the trace):

- Yes on "Start battle?" -> flow mode 6: the schedule starts (`FUN_08947ffc`) and each
  entered team's rating (team card +0x338), battle count (+0x330) and wins (+0x334) are
  copied aside (KeepMatchTeam `FUN_08838f64`). A Full League picks every pair's map and
  seed up front.
- The progress screen's result 1 -> mode 3 builds the battle (`FUN_08949e6c`): the
  card's CBattleParam (+0x228) whole, battle kind 3, the schedule's home team in the
  game's team slot 1 (the lower team on the result screen) and the away team in slot 0.
- After the battle (mode 5) the Battle Mode record "battles" goes up by one and the
  progress screen comes back (mode 7). A battle ended from the battle menu gives no
  result and the progress screen opens in its mode 6, "Battle stopped." (0x61); circle
  or cross then stops the whole match.
- Finish (result 3, mode 0xB): the kept records are written to the team cards
  (ReturnMatchTeam `FUN_08839084`) and the card's matches played (+0x390) goes up by one.
  Stop (result 2, mode 0xA): the kept records are dropped, the team cards don't change.

**The map and seed of each battle** (`FUN_08948798` tournament, `FUN_08948e14` Half
League, `FUN_0894901c` Full League): with Fixed Random Number Mode (+0x374) the game's
MT19937 (`game_rng.h`) is seeded from +0x378 and its (battle + 1)'th number v gives the
map, list[v % n] of the allowed maps (+0x310), and the land's seed v. The battle number is
the tournament's current match, or the league pair's place in the table. Without it the
draw is random. The battle's own seed (+0x6d0 of the battle setup) has no counterpart in
the port: **not ported**.

**The battle order** (`match_schedule.c`, CTournamentGame `FUN_08adaa74..` with
TOURNAMENT::CTree `FUN_08ada35c`, CLeagueGame `FUN_08929500..`): the tree's matches are
played deepest first, left to right; a draw sends nobody up (the other side wins the
next match without a battle). A league plays every pair once (Half) or twice (Full, home
and away swapped in the second half). Tested by `ctest -R match_schedule`.

**The rating** (`FUN_08839acc`, after each battle, on the kept records): both teams count
a battle and the winner a win. If the ratings differ by 400 or less the winner takes
20 + sign(gap) x floor(|gap| x 0.05) from the loser (gap = loser's rating - winner's), so
beating a stronger team pays more; clamped to 0..99999999. On a rated card (+0x38C 1)
only the card's own team changes when it meets an installed one. The result screen
(kind 3) shows "Rating" (design text 0xEE) with "%5d" and "(+%d)" / "(-%d)" instead of
the durability averages while square is toggled on (sound 0x10). Tested by
`ctest -R match_schedule` (the rating checks).

**The progress screen** (modes 0 tournament / 1 league):

| Input | What it does |
|---|---|
| circle | start the next battle now (sound 0xD); after the last battle: the Ranking (0xC) |
| cross | "Stop the match?" (0x5A, cursor on No, sound 10) |
| square (league) | switch the table's display: durability left, OKEs left, time the leader fell, win/loss (sound 0x11) |
| triangle held + D-pad (league) | Change Battle Card: the next battle moves to another unplayed cell of the half being played |
| nothing | the battle starts by itself after 20 seconds (5 when the battle speed is Fast); any button held starts the count again; the last 5 (3) seconds show 0xB0 |

The help window shows "%s vs. %s" with the home team first and which battle it is
(0xA4 final, 0xA5 semifinal, 0xA6 other tournament match, 0xA7 Half League, 0xA8 / 0xA9
Full League first / second half), then "Completed ..." (0xAA-0xAC). Key guides 0x7B-0x7E
(a league's right-aligned), the Ranking's 0x7F. Title band: the match type (strings
3-5), then "Ranking" (6).

The league table (CResultTableWnd `FUN_08931054` / `FUN_0892f70c`): above the diagonal
the first half's battles, below it the second half's; a played cell shows the row team's
view, its value in colour 1 (0x0080FF) and the other team's in colour 2 (0xFF3399); the
corner names the display mode (pointer table 0x08c80ed0). The cursor cell is the next
battle.

The Ranking (CRankingWnd, `FUN_08a3f9a0`, rows `FUN_08a3ef98`, scores `FUN_08a3f618`
tournament / `FUN_08a409a0` league, sorted by `FUN_08b41288` with `0x08a3f570`): a
tournament scores (deepest depth - the shallowest match the team reached) x 1000 + 3 for
its last match won, 1 drawn; a league wins x 3 + draws. Teams with the same score share a
place (it isn't written again). circle -> "Finish?" (0x5B), cross -> back to the table,
up / down scroll a row (a press at an end wraps, `FUN_08a3ff28`).

**Guesses in the port** (not traced, or traced but not compared with PPSSPP):

- The tournament tree's winner lines: the game has a red and a pulsing line list
  (`FUN_08adce90`, not traced); the port draws a winner's line red and the next
  battle's lines pulsing.
- Where each value sits in a league cell, the corner label's place, which cells
  triangle + D-pad steps over.
- The Ranking window's names and places: the trace reads white (0xFFFFFF with the
  window's alpha), but the owner's PPSSPP shot shows them dark grey (0x404040, measured),
  so the port draws 0x404040; where the dark colour comes from isn't traced. A short
  string after the place (PTR_DAT_08c85640) is set at run time and isn't drawn.
- The chart or table is not drawn behind the Ranking (owner's PPSSPP shot).
- The league W/L/D counts (traced, `FUN_08a3ef98` / `FUN_08a3f4cc`): mark at row + 2,
  count at row + 1 in colour 8 (dark grey), two places 9 apart, the tens left out when 0;
  matches the owner's PPSSPP shot.
- The land seed for maps whose land isn't made from a seed (map +8 == 2).

### Matchmaking in Network Play (port, 2026-12-12)

From the Battle screen after a Network Play room. The host drives, the other PCs show
the same screens (docs/network-play.md 3.6). Select Team lists only the room's two
teams; Change Match Name and Transfer Match Data are greyed with 0xC2 "Can't use during
wireless play."; the save's cards are kept aside during Network Play and changes to
them aren't kept (port choice). How to use it: docs/mod-features/network-play-pc.md.

### The windows beside the menus

The info window (+0x60, `FUN_0894a310`, kinds set by `FUN_0894ac70`) shows the selected
card (CMatchCardWnd), the map (CStageInfoWnd) and the entered teams' emblems:

| Kind | Screens | What shows (y slides to) |
| --- | --- | --- |
| 0 | top menu | card, small (0xD2 x 0x53), y 0x22; emblems 8 a row (0x114 x 0x4F), y 0x78 |
| 1 | Select Match Card | emblems 4 a row (0x90 x 0x8F), y 0x32 |
| 2 | Rules | card, large (0xFD x 0xE0), y 5; map, y 0x92 |
| 3 | Limited | card, large, y 5 |
| 4 | Map | map, y 0x50 |
| 5 | View Match Chart | "Fixed Random Number Mode" (0x4F) at (0x16E, 7) when on |

The small card shows "MATCH%02d", the name, Limited (Yes/No), Match and Conditions; the
large one adds the five limits, Entered Team, Match Time, Damage Settings and the barricade.

## Verified vs guessed in the port

- **Verified** (read from the code above): the menus, their items, order, help strings and
  greying rules; the popup lists, their rows and widths (`0x08c00410`), x 0x8C and y offsets
  under the title; the card data layout and the new-card defaults; the messages and
  questions.
- **Checked against the owner's PPSSPP shots (2026-12-05, all 16 screens)**: the
  info window places (card, emblems, map), the Rules map window without its top
  (mode 0), the popups (x 0x8C, Barricade at title + 0x28, 13 rows in 0xC6, the scroll
  bar outside the window), the Damage Settings window, Select Map's row, scroll and
  arrows, Select Team's entered card (FUN_08acd6a4: darkened, lc_cur frame, bm_entry at
  (+0x55, +0x29)), the tournament tree's places (FUN_08adc718) and the Transfer Match
  Data count window (FUN_089456d0).
- **Measured, not found in the code** (guess): the popups' row
  colours (current value 0x98A88A, cursor 0x3F3F3F, both (111, 130, 120)); the count window's place and size; the
  tree's team boxes (ts_hyo_fr_l with ts_hyo_kakoi round it) and VICTORY's place;
  Select Map's cursor (bm_selec, added); every animation.
- **Read from the code in the second pass** (owner: "fix the stuff that's still different"):
  - menu button text sits at x + 8 (CTopMenuWnd, FUN_08ad6634); the port used 12 on
    every sub menu, which was the 3 px PPSSPP showed. Changed in every sub menu that uses
    the shared menu (Battle, OKE Config, Shop, Team, Matchmaking).
  - the tournament tree (TOURNAMENT::CTree FUN_08ada35c): n - 1 match nodes; each node
    takes the next two nodes as its children and the rest split, the first half (rounded
    up) to the left child (FUN_08ada6fc); a side without a child node holds a team, teams
    numbered left to right (FUN_08ada9b0); a node's place is its depth and its slot as if
    the tree were full (FUN_08ada820). This is the same split as the port's (n + 1) / 2,
    checked in cloud shots with 3, 5, 8, 11 and 16 teams.
  - the tree lines (FUN_08adc888) are drawn twice: a 0x23000000 shadow 2 px right and down,
    then the line 0xFF606060. Team boxes at x 2 (left) and 0x13A (right), 9 above the line
    (FUN_08adc21c). The winners' red (0xFF4040FF) and pulsing lines need played matches.
  - the league table (CLeagueWnd, Create FUN_0892fa48): 0x17 + 0xA6 row headers 0x13 high
    (number, 16 x 16 emblem, name), 0x35 column headers (number, emblem), fr_m cells, a dash
    in a team's own cell, the d-pad moves a lit cell (bf_mpil). Checked in a cloud shot with
    two teams; not compared with PPSSPP.
- **Card stacks** (second follow-up): the cards scrolled out of Select Match Card and
  Select Team are drawn as the game does, on a 3D cylinder round the x axis, 3 degrees a
  card, through a 45 degree perspective camera (CTeamCardList FUN_08aceeb4 with sizes from
  FUN_08ad1948; the Match Card list's copy FUN_08940eb4 / FUN_08943358). Pictures: 0x2F1
  (match cards), 0x34 (Matchmaking's Select Team, list mode 0xB), 0x33 (list modes 2 / 3:
  Team Formation and the Battle Arena, which share team_card_list_draw). The maths is in
  `ui_card_stack_draw` (ui.c); `chexa-card-stack-test` checks it against the owner's
  PPSSPP shots (first card (205, 186) vs (205, 185) and (146, 193) vs (146, 196)). Not
  ported: the scroll ease of the stack (+0x114 / +0x12C) and its slide-in (+0x174).
  Team Formation's and the Battle Arena's stacks are not compared with PPSSPP. Select
  Team also got its scroll bar, and Select Match Card its third, half-hidden row.
- **Known differences left**: Change Match Name uses the port's keyboard (the game opens
  the PSP system keyboard, sceUtilityOsk, which PPSSPP draws with its own look; there is
  no game art to copy).
- **Start Match**: ported 2026-12-12, see "Start Match" above for its guesses.
- **Rule check (ported 2026-12-11)**: entered teams are checked against the card's
  rules (strings 0x62-0x6E, greyed View Match Chart / Start Match); see
  [team-rules.md](team-rules.md). The mark on a breaking team's row isn't drawn.

## Transfer Match Data (ported 2026-12-11)

How it works in the game (Ghidra export; the port does the same unless marked):

- **CMatchFileWnd** (ctor `FUN_0895afd0`, update `FUN_0895c394`): mode 0 Import, mode 1
  Export; save type 7 (the `MATCH` folder, `ULJM05698MATCH`) or 8 (`RATE`). It runs
  CSaveMngr's own file list: check (exec 6), then save (exec 1) or load (exec 2). New
  Data opens the keyboard on the first free `MATC<n>` / `RATE<n>` (1-1024,
  `FUN_08a6556c` / `FUN_08a65764`), 8 characters, A-Z and 0-9.
- **Export** (`FUN_088edd0c`) writes a **CExportMatchData**, 0x40FF8 bytes:
  - header 0x148 (`FUN_088ececc`, `FUN_088ed05c`, checked by `FUN_088ecf68`): `CEMD`,
    0x148, version "0.0.44" (8 bytes), +0x10 type (0 plain, 1 encrypted), +0x14,
    +0x18 name, +0x34 teams (2-16), +0x38 different OKE cards (1-32), +0x3C match
    style (0-2), +0x40 the rules (0xE8 bytes);
  - CExportMatchDataInfo 0x40EB0 (`FUN_088ed400`, `FUN_088ed74c`): +0 0x20, +0x20 name,
    +0x3C teams, +0x40 OKE cards, +0x44 16 team ids (16 bytes each), +0x144 16 team
    cards **in battle order**, +0x3544 32 OKE cards (each card once, members pointed at
    them), +0x40D44 style, +0x40D48 rules, +0x40E30 25 stage words, +0x40E94 fixed,
    +0x40E98 seed, +0x40E9C card id, +0x40EAC rated flag (0 on export).
  - IsValid (`FUN_088ed4f0`): every team used, with a member, and the OKE type
    weights of its members (0x08c1c1d0, read from the EBOOT) summing to 1-3.
- **Import** (`FUN_088ee128`, `FUN_088edd74`, `FUN_088ee494`): the first free Match Card
  is reset, the OKE cards go to free OKE slots and the teams to free team slots, all
  with **status 3** ("installed": they can't be edited or exported), members remapped;
  each entry gets the file's team id, the team's rating (+0x338) and the rated flag
  (+0x18); the card gets name, style, rules, stages, fixed, seed, id, +0x38C = rated
  flag, +0x390 = 0, status 3. A type 1 file is decrypted first with Blowfish and the
  pack's `key/match.dat` (`FUN_088ee3d0`; `blowfish.c`).
- While choosing a file to import, the file under the cursor is read (`FUN_088ee1e8`)
  and the count window shows it counted in (`FUN_089453f8` rows 1 / teams / OKEs). The
  port shows it **added** to what is in use, red past the limit (guess: the window's
  draw isn't traced). The CMatchCardWnd preview of that card is **not ported**.
- No room: CSaveMngr help 0x22 / 0x23 / 0x24 (`FUN_0895bbd8`).
- **Export Results** (`FUN_088eef54`) writes a **CExportRatingData**, 0x1E0 bytes:
  header `CERD`, 0x28, version, +0x10 type (always 1); the body 0x1B8 (+0 0x20, +0x20
  the card's id, +0x30 count, +0x34 16 x 0x18 entries: team id, entry rating, team
  rating) encrypted with `key/rating.dat`. It is refused unless every entered team is
  installed and came with an id, so it only works for **rated cards made outside the
  game** (the in-game Export writes zero ids). Guess: an official tournament service
  of the time handed out the rated cards and took the results back. No in-game import
  of results was found.
- **Delete** (`FUN_08950954` -> CCardOperation's walk `FUN_0889aac0`, not traced): the
  game's warning (string 0x5D) says an installed card's teams and OKEs go with it. The
  port deletes the card's status 3 teams and their status 3 OKE cards (the port's
  reading of the walk).
- The save manager's messages ("Match Card saved.", ...: the tables at 0x0048779C) are
  shown on the help line; the game shows them in its message box (**differs**).

Test: `chexa-match-transfer-test` (ctest `match_transfer`): export, save, list, read,
install, no-room refusal, delete; with the disc and EBOOT also the Blowfish test
vector, both key files, an encrypted rated file and Export Results.
