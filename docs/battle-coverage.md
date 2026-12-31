# Battle weapons, projectiles, mines and effects: coverage

This page lists every family of battle weapon, projectile, mine, model and effect,
which game functions run it, and how far the port has got. It holds **no game
tables or names**: run the inventory to see the names from your own EBOOT:

```sh
CHEXA_DISC=/path/to/disc ./build/pc-m32/chexa-battle-test --weapon-list
```

It prints the 59 weapons (type, ability, category, bullet or dispenser, models,
hit/ground effects, split child) and the 37 bodies (weapon slots, the WEAPON2 mount
and aim bones, which weapon types each slot takes).

Status words: **real** = ported from the game's code; **stand-in** = the port does
something in its place; **missing** = not done; **guess** = a reading that isn't
certain. "Not tested" means not checked on Windows or against PPSSPP.

## Where the data is (Ghidra addresses)

| Table | Address | Read by |
|---|---|---|
| Weapons (20 bytes: type, ability, bullet, dispenser, category) | `0x08bd5574` | `SW_WEAPON` in the sweep, `battle_sim.c` fire code |
| Weapon names, help text | `0x08c7b44c`, CHardString `0x4D + id` | `oke_weapon_name` |
| Bullet flight (0x34 a row, finished at start-up by `FUN_08814920`) | `0x08c69c74` | `float_at(0x00465C74 + ...)` |
| Bullet stats (0x14: attack, heat, flags, ?, kind) | `0x08bcb1a4` | `bullet_stat`, `bullet_blast` |
| Bullet models, effects, sounds (0x28) | `0x08bca59c` | `battle_shot_models`, `impact_fx`, `ground_fx` |
| Split rows (0x1c) | `0x08c69408` | `split_shot`, `split_due` |
| Dispensers (0x34) | `0x08bcb8dc` | `mine_tick`, `aerial_mine_tick`, `blow_mines` |
| Bullet models (61 GMO names) | `0x08c7a498` | `battle.c` |
| Model effects (49) and fast billboards | `0x08c7b204`, `0x08c7b38c` | `battle.c` `draw_fx3d` |
| Body table (0x68 a body: move type at -4, flight K/up/down `+0x48/+0x4c/+0x50`) | `0x08c14d80` | `flight_setup_oke` |
| Option uses | `0x08bd5fe0` | `setup_options` |

## The sweep test

`ctest -R battle_weapon_sweep` (`chexa-battle-test --weapon-sweep [--body N]
[--weapon N]`) fires every weapon the game lets each body carry in each slot (1923
cases) at an enemy 50 units ahead and checks: the mount has a WEAPON2 bone (MOUNT),
the aim bone ends within 20 degrees of the target unless at its PARTS2 stop (AIM),
something fires (FIRE), the first shot starts at the muzzle and not under the ground
(MUZZLE), one round makes the table's count of bullets or one mine (COUNT), splits make
the split row's count of children (SPLIT), every live bullet and mine has a model that
loads (MODEL), the muzzle, launch, hit, ground, split and blast effects play (FX), no
NaN (NAN), no bullet lives past 20 s (STUCK), and flag-0x20 ground blasts next to the
enemy hurt it (BLAST). Each failure prints one line. Without the disc it skips (77).

## Families

| # | Family | Game code | Port status |
|---|---|---|---|
| 1 | Aiming, mounts, muzzles | `FUN_088509bc` (UpdateTurret, aim bone = WEAPON2 2nd number `+0x9794`), `FUN_08851d30` (muzzle), `FUN_0883f7d0` / `FUN_0884df08` (flight height) | **Real**: `update_turret`, `muzzle_point`. Fixed in this batch: flying (move type 4) and hovering (type 2) bodies now hold their height (start altitude = the map's highest point + 10 rounded up to tens, 20-100, `FUN_08869a28` / `FUN_08862ce4`; matches PPSSPP's H:30M on a flat map; hover 1.5, bob, climb/fall limits), so their muzzles are no longer under the ground. Not tested |
| 2 | Bullet models, trails, smoke | `FUN_0881026c` (draw), `CMissileSmokeMgr` | **Real**. Fixed in this batch: the renderer only knew bullet rows 0-71, so the mines' child bullets (rows 72-76) were drawn as lines with no smoke |
| 3 | Hit, ground, split effects | `FUN_08813fa4` (collision), `FUN_0881062c` / `FUN_0881086c` (hit / ground effect), `FUN_08811580` (split), `FUN_0881f11c` (area blast), `FUN_08816138` / `FUN_08816014` (mines blow), `FUN_0881098c` / `FUN_08810af8` (Sonic Blaster wave) | **Real**: hit and ground effects and sounds, split. Added in this batch: the area blast of flag-0x20 bullets (30 units, every OKE but the shooter, damage max(10, (30 - d) / 30 x 50), effect 0x30 on an OKE / 0x10 on the ground), the mine-clearing kind 0x11, the Sonic Blaster wave ending missiles and mines within 30 (any side). Also the wave's bend of shots flying at it (`FUN_08810af8`, shared with the Projectile Deflector option). The wave's visible rings: `FUN_088125e0` plays effect 0x30 (`ef_snbwav`) every 16 units the wave flies, along its flight; a Flying Decoy (bullet 0x30) under 1.8 s old plays 0x2b (`ef_dec00`) every 2.5 units. **Guess**: the blast hit's part/box is a **guess** (none) **Burning** (2026-12-19, gap 2): a hit with flag 8 (Napalm Rain's shell 0x14 and bomblets 0x34, Black Panther's 0x38, ...) sets the target's burn time `+0xb13c` to word 3 / 30 s (`FUN_0884d284`); see battle.md "Burning". |
| 4 | Launchers and shells | `FUN_08811940` (lob), `FUN_088125e0` (fall) | **Real** (PR 100, PR 108 audit; re-read 2026-12-11: every per-bullet branch of `FUN_088125e0` is now ported). Fixed 2026-12-11: Earthquake (weapon 47) and Polar Bear (weapon 48) shells never split in the port, because their split row has no reach; the game splits a shell once its age passes the row's time (`FUN_088125e0`, +0x198). The port now does that for rows that have a child. **Unsure**: by the code, rows with no child (Sonic Blaster wave, Jamming Fog) would also end at their time, but PPSSPP shows the fog lasting longer, so the port leaves those alone |
| 5 | Ground mines | `FUN_088167a8` ground branch (+0x18 = 13), `FUN_08815948` (launch), `FUN_088151f8` / `FUN_08815430` (searches), `FUN_088156c8` (landing), `FUN_0881504c` (owner's kick), `FUN_08865a2c` (contact) | **Real** (added in this batch): thrown, falls and lands; searches by +0x1c (0: anti-air, a target at least 12 above, less near it; 1: within -10 to 8 of its height); by +0x20: 0 rolls at the target and jumps at it within 12, 1 pops up 85 degrees and fires while falling, 2 fires; touching an OKE of another team blows it up with the dispenser's attack and heat; its own team kicks it away (its layer only after 0.3 s). Since 2026-12-30 the push follows the slope, and a rolling or landed mine turns, its box too (test `battle_mine_turn`, battle.md "Mines that turn"). **Launch smoke** (2026-12-19, every dispenser, ground and aerial): effect 0x22 (`ef_smk00`, camera facing) each 30 Hz frame of the mine's first 0.15 s, played with a life of 1.5 s and the mine's matrix with its diagonal halved and Play's flag 1, so its draw (`FUN_08b11198`, `+0x4a & 1`) sizes it by the matrix's row lengths: half size, since a dispenser's matrix is the identity until a ground mine rolls (`FUN_08815948`). The port drew it full size (the gap 2 shots' "white glare"); a mine already rolling in its first 0.15 s would be a little larger in the game (simplified). Test `battle_ground_mines`. The flight, landing, rolling and the roller's landing smoke are compared with PPSSPP (battle.md "Mines that turn"); the rest isn't |
| 5b | Aerial mines | `FUN_088167a8` aerial branch | **Real** (PR 108) climb, bob, search, volleys. Fixed in this batch: the height search only takes flying bodies (move type 4), and touching an OKE blows the mine up. The heavy-gravity branch (stage gravity kind 2, `FUN_0885fcd4`; listed here before as "low-gravity") and the 2 pieces of a spent or landed mine: ported 2026-12-19 (test `battle_avalanche`); not compared with PPSSPP |
| 6 | Missiles, homing, decoys | `FUN_088125e0` aim and steer, `FUN_0881ed88` (the OKE manager's per-OKE Interference flag, set from `FUN_0883dfec`), `FUN_088113f8` (decoys, kind 0x12) | **Real**: steer, split (PR 102). Added in this batch: the Flying Decoy (bullet 0x30) climbs instead of chasing; a missile whose target let go of a decoy under 1.8 s ago turns to the nearest one; a missile whose target runs Interference (option 1) aims only every 0.2 s, at the target moved 15 at random along its own x and y axes. (The brief's "Odin wobble" is this Interference jitter.) Test `battle_missiles`. Added: bullets 0x43 / 0x44 (the children of Earthquake and Polar Bear) home on mines. At the split (`FUN_08811940`) up to 8 mines of either side within 100 are listed (ground `FUN_08816218`, aerial `FUN_08816354`), child k takes mine k mod n (+0x1c0) and aims at it (`FUN_08815ec0`); a 0x44 within 30 of its mine splits again. Their kind 0x11 blows mines up. Test `battle_mine_homing`. Not tested on Windows / vs PPSSPP |
| 7 | Beams and railguns | `FUN_0884cc40` (muzzle), railgun ground shock, `FUN_0881026c` (bullet draw) | **Real** (mostly). Re-read 2026-12-11: the bullet draw (`FUN_0881026c`: two models, head scale 1, second model by the row's `+8`, at the bullet's matrix) matches the port; each model's own GMO matrix (`FUN_08b0a048`, at launch) isn't applied (**unsure** whether any bullet model has one other than identity). Not checked vs PPSSPP **Muzzle light** (2026-12-19, gap 2): the flash's short white light on the shooter's model (`FUN_08b1837c`), see battle.md "Effects". |
| 8 | Melee effects | `melee_frame`, effect 0x07 | **Real** (mostly). Re-read 2026-12-11 (Collision `FUN_08865a2c`): an attack segment's hit plays 0x07 (`ef_dm00`) at the hit bone's matrix, as ported. Same function, ported 2026-12-11: with a barricade (CBattleParam `+0x10`, scene `+0xd4bac`: 1 wall, 2 damaging) an OKE whose box reaches past a wall (map size / 2 from the middle) is pushed back in, plays 0x2e `ef_wal00` (0x2f `ef_wal01` on a damaging one) on the wall facing in at bone 0, and on a damaging one loses 50 HP a frame. Fixed 2026-12-19 (gap 2, row 2.7b) to the game's rule: the box is the one round the hit boxes (`+0xb164`), x 0.8; the push is `FUN_0883f688`: 600 plus 900 x the outward part of the frame's move, added to the knock-back (`+0xb040`), and the position is never put back (the port used to pin the OKE to the wall, so a flyer knocked into it glowed until the end). Test `battle_walls` (a walker and a flyer driven out at 30 units/s leave the wall within a second). Not ported: `+0xaf10` (reader not found), the ground step `+0xb5c0` (taken as 0), the ragdoll push of a knocked-down body. Ported 2026-12-11: an attack segment meeting a scenery box takes the body's attack off its HP (`FUN_08aac39c`) with sound 0x56 and no effect, or breaks it; bodies are pushed out of scenery boxes (test `battle_scenery_block`) |
| 9 | Weapon parts on the body in battle | `FUN_0885a8bc`, `FUN_0885bfd0`, `FUN_0885b938` | **Real** (2026-12-19): the card's weapons. `FUN_0885b938` overwrites the body file's weapon list (`+0x2C`) with the card's (hardware `+0x258`, `FUN_089ed2dc`) before `FUN_0885b794` puts it on the new model, so the file's `!EQUIPMENT` defaults never reach a battle OKE; an empty slot keeps its mount's `PARTS2` part. The old reading (defaults only) missed `FUN_0885b938`; PPSSPP's gap 2 shots (2.1a) show the card's shapes. Port `okemodel_set_battle_weapons`, test `oke_view` ("battle mounts"). Not compared with PPSSPP after the fix |
| 10 | Option parts | `FUN_08851d30` option loop, `FUN_0884c24c` wreck blast | **Real** (2026-12-11, not checked vs PPSSPP): energy tank (5), acceleration (6), rapid fire (8), Interference jamming (family 6); every running option of part 1 or 6-10 costs 0.5 energy and adds 2 heat a frame (heat capped at 120%, `FUN_0883d960`); self-repair (2) +1 HP a frame up to max; cooling each frame = the cooling part's value (`0x08bd5ee0`), +1 with armour type 4, +10 per running self-cooling (3), plus the stage's radiation level (stage setup row `+4` → `0x08c392d4`); over the heat limit -1 HP a frame, at 119% or more -2 (`FUN_0883d7f4`); self-destruct (4) +200 heat, then when its timer ends the OKE is destroyed and its wreck blast scales by the number of crash parts (`0x08bd28ec`: radius 50 × f, 20-800 damage, `FUN_0881f11c`); radar (7) doubles the search range (500 → 1000) for chip searches and the counters; shield (9) damage × 0.7; projectile deflector (10) bends bullets within 22 units and 60 degrees by 0.0698 rad a frame (`FUN_08810af8` / `FUN_0881103c`). The shield tints the model 0xffffc0c0 (checked against PPSSPP 2026-12-11: blue-purple). **Missing**: the 70-100% heat orange tint (its code, `FUN_08b0a330`, is not in the export); chip search results are not clamped by the radar range. Test: `battle_options` |
| 11 | Wreck debris (`_b` models) | `FUN_088412b0` (part breaks), `FUN_08a6a7ac` (SetBoneStatus), CFragmentMgr `FUN_088f04a8` / `FUN_088f13dc` / `FUN_088ef87c`, `FUN_0884c24c` | **Real** (2026-12-11, not checked vs PPSSPP): a broken part is drawn as its `_b` twin and stays on (the port used to hide it and everything below it) and throws three pieces (`ef_piece00`-`02`, bullet models 57-59) at 36-43 plus half the hit's push; the wreck blast (no crash parts: up to 4 random bones burst with effect 0x13 or 0x14) is followed by the OKE flying apart, one fragment per bone drawn as its `_b` part, at 50-80 in a random direction (upwards near the ground), spinning, smoking (effect 0x23 or 0x1e one frame in eight), each throwing two pieces, and two more hopping off where it lands; everything falls at the stage's fragment gravity (`0x08c392e8`: 58.8 / 9.8 / 548.8). **Guess**: the hit's push is taken as the shot's velocity; the whole OKE is no longer drawn once its fragments fly. **Missing**: the smoke's scale (2 / 3) |

## Others: Jamming Fog

Jamming Fog (weapon 46, bullet 0x2d), ported 2026-12-11 (it did nothing in the port before): `FUN_088125e0`
lets the cloud go once the bullet is 2/3 s old, 28 `ef_jfg00` puffs (effect 0x2c, camera-facing) flying
out at 80 a second in a fan of -45 to +45 degrees for 1 s; while the bullet is out the battle's
visibility (CBattleScene `+0xd4b88`, 500) drops 10 a frame down to 50 (`FUN_088614d0`), and it comes
back by the stage's rate (`0x08bd7614` by stage row: 12, 6 or 30 a second) up to 500 (`FUN_088689c8`).
The visibility is every OKE's search range (`FUN_08820a14` -> `+0x9f8c`), so jammed OKEs find nothing
past 50 (Radar still doubles it). On a stage with fog the fog thickens toward blue (`FUN_08864650`).
**Guess**: the puffs' size 0.25 (the code scales the bullet matrix's diagonal by 0.25). Test:
`battle_jamming_fog`.

## Also missing

- Mines can't be shot by ordinary bullets, and that matches the game: the bullet collision in `FUN_08865a2c` only reports an OKE (1), a scenery piece (2) or the ground (3), and `FUN_08813fa4` acts on those. Mines are only cleared by kind 0x11 bullets (`FUN_08816138`, 30 units), the Sonic Blaster wave and the mine-homing children of Earthquake and Polar Bear.
- Scenery (2026-12-11): bullets and mines meet the rocks' and buildings' boxes, the objects lose HP and break or blow up (see docs/battle.md "Scenery (rocks)"). Bodies are pushed out of the boxes and melee hits them too (part 2). Flying fragments (a wreck's bone fragments, the rubble's stage fragments) hit them too, with effect 7. Fragments hit OKEs too (any team, until the OKE's final blast), for their damage at the hit box's bone, with effect 7.
- Turret Firing Direction.
