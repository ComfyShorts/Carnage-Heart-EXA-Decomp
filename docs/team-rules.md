# The team rule check (CBreachRegulation)

Ported 2026-12-11 (`src/game/team_rules.c`, test `chexa-team-rules-test`). All
addresses are Ghidra addresses. "Real" means read from the Ghidra export; anything
else is marked.

## What the game checks

`CBreachRegulation::Check` (`FUN_08891fc8`) checks one team against a rule set
(`CRegulationDataBase`, 0xE8 bytes). A Match Card keeps its own rule set at `+0x228`.
Team Formation and the Test Program each make a fresh one (ctor `FUN_08a40d10`) that
allows every part and 3 OKEs a team.

### Team breaches

| # | Breaks the rule when | Game |
|---|---|---|
| 0 | the team is unused, a member is on a blank OKE card, or there is no member | `FUN_0889ce9c` |
| 1 | the rule allows fewer than 3 OKEs and more members than that are on cards in use | `FUN_08891638` |
| 2 | the team's weight is more than the rule's OKEs | `FUN_088916a8` |
| 3 | two or more manual OKEs (a program holds a chip that reads the pad) | `FUN_08891998` / `FUN_088916e0` |

The weight is the sum of each member's body weight from the byte table at
`0x08c1c1d0` (`FUN_089f3e90`): Hades 3, Nidhogg 2, every other body 1.

### Member breaches

Body, weapon (with ammo), option, CPU, chip and program / manual kind not allowed by
the rule set, and "overloaded": the OKE carries 130% or more of its payload
(`FUN_089edf40` gives 3). The overload check has no rule: it always applies.

## Where the game runs it (all real)

| Where | What happens |
|---|---|
| Team Formation opens (`FUN_08ac0b3c`, from Initialize, after installing and importing a team) | Each of the 16 teams is "repaired" (`FUN_08890f04`): members that break a rule are dropped, then any manual OKE after the first, then members from the third slot back until the weight fits. If the team still breaks a rule, all its members are dropped. A team with breach 0 (blank member, no member) is left alone. |
| Register Member opens (`FUN_08ac7f7c`) | The same repair on that team. |
| Register Member: a card is chosen (`FUN_08ac8144`) | The card alone is checked first, then the team with the card in the slot. The answer is shown in a dialog with the error sound (mode 0x14). |
| Test Program starts (`FUN_08824084`) | Both battle teams are marked in use and repaired. |
| Test Program: Select OKE to Test (`FUN_0882ae04`) | As Register Member, plus: a manual OKE can't join when the other team already has one. |
| Matchmaking (`FUN_08b88c20`) | Each entered team is checked against the card's rule set; see below. |

### Register Member's answers and messages

| Answer | Meaning | Team Formation string | Test Program string |
|---|---|---|---|
| 0 | registered | - | - |
| 6 | too heavy | 0x20 (body name, spots it takes, spots left) | 0x26 (same three values) |
| 7 | a second manual OKE | 0x22 | 0x28 |
| - | a manual OKE on the other team (Test Program only) | - | 0x29 |
| 8 | the OKE is overloaded | 0x23 | 0x2B |
| 9 | a blank OKE card | 0x24 | 0x2C |
| 10 | anything else | 0x25 | 0x2D |
| other | failed | 0x26 | 0x2E |

"Spots left" is 3 minus the team's weight, plus the weight of the card the slot holds
now. The numbers come from the screen's table of "0".."3" (`0x08c8ba48`,
`0x08c6ad38`). The Test Program's 0x26 orders its placeholders differently from Team Formation's
0x20, but the game passes the values in the same order to both, so the Test
Program's English message reads oddly; the port does the same.

### Matchmaking

For each entered team, in order: the rule check (string 0x62 blank / no member, 0x63
too many OKEs with the number, 0x64 too heavy, 0x65 two manual OKEs, 0x66-0x6B the
first OKE that uses a forbidden body / weapon / option / CPU / chip or is overloaded).
Then manual OKEs are counted per controller port and per card: a manual OKE breaks the
rule when its port has two or more among the entered teams, or its card is entered
twice (0x6C offline, where every manual OKE is played with the one pad; 0x6D in
Network Play, where each player's own OKEs use their own port, so each PC may bring
one manual OKE; `FUN_08b88c20` with `FUN_089815fc` / `FUN_08980cb0`). With the condition Defeat Leader
(3) the first slot must hold a member (0x6E). Any breach greys View Match Chart (help
0xBF) and Start Match (0xC0), and Select Team shows the text under the cursor when the
team is entered.

## What the port leaves out

- The dialog's button label isn't traced; the port shows "Close", as Replay's notice
  (guess).
- Matchmaking's Select Team also marks a breaking team's row (`+0xB8` of the list
  item); how that mark is drawn isn't traced, so the port shows only the help text.
- Register Member's slot states 1 and 2 (a slot taken by a heavy OKE, answers 1 and 5,
  `bf_noentry0`) aren't ported, as before.
- The Network Play paths (manual OKEs counted per controller port, `FUN_088917c4`,
  strings 0x2A and 0x6D) are for the Network Play PRs.
- The Battle Arena's team window that lists breaches (`FUN_08a41874`, `FUN_08b7b5f0`)
  isn't ported.
