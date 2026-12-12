# Start Test Program uses the OKE in progress (option, on by default)

**Not in the original game.** In the PSP game, Software Setup's **Start Test Program**
runs the battle set up in Battle > Test Program exactly as it is: only the OKEs
registered on its Enemy and Friend teams fight. If the OKE you are editing isn't one of
them, the game asks *"Start the Test Program without the OKE in progress?"* and then
tests the other OKEs, not the program you are writing.

The port changes that, because the owner asked for it: **Start Test Program always puts
the OKE you are editing on your (Friend) side.** This is the one port option that is
**on by default**; turn it off for the game's own behaviour.

## What it does

When you choose **Start Test Program** in Software Setup's menu and answer **Yes**:

- The OKE in progress (the card you are editing, with the program as it is on the grid
  right now, saved or not) fights as **Friend 1**, on Friend 1's formation spot.
- If it is already on the Friend team, nothing changes: the Friend team fights as it
  is registered.
- Otherwise it takes **Friend 1's place**. Friend 2 and Friend 3, if you registered
  any, still fight beside it. The OKE that was Friend 1 sits this test out. Battle >
  Test Program's team list itself is **not** changed.
- **Everything else still comes from Battle > Test Program**: the Enemy team, the map,
  map size, barricade, test time, damage settings and conditions.
- The Friend team can be empty: you only need an OKE on the **Enemy** team. With no
  enemy the port still shows "There's no OKEs on the enemy team." and doesn't start.
- The question before the battle is the game's own *"Start Test Program?"* (the one the
  game asks when the OKE in progress is in the test). The *"... without the OKE in
  progress?"* question doesn't appear while the option is on, because the OKE in
  progress is always in the test.

After the test you come back to Software Setup, as in the game.

## How to use it

It is on already. To test the program you are writing:

1. Once, in **Battle > Test Program**, set up the enemy: **Select OKE to Test >
   Enemy**, and pick an OKE. Set the map, test time, damage settings and conditions
   there too if you want.
2. Go to **OKE Configuration**, pick your card, **Software**, and edit the program.
3. Press **Triangle** (keyboard: the key bound to Triangle) to open the Software Setup
   menu, choose **Start Test Program**, then **Yes**.

**To turn it off** (the game's own behaviour):

1. Press **F1** (keyboard) or **START + SELECT together** (gamepad) to open the settings
   menu.
2. Choose the **Port features** tab, page **Features**.
3. Untick **Start Test Program uses the OKE in progress**.
4. Close the menu and **restart the game**.

Or set it in `settings.ini` (in the `data` folder next to `CarnageHeartEXA-PC.exe`):

```
[port]
test_oke_in_progress = no
```

## Limits

- The setting is read when the game starts, like the other Port features.
- Only Software Setup's Start Test Program is changed. **Battle > Test Program > Start
  Test** still uses only the registered teams, as in the game.
- If the OKE in progress is also on the Enemy team, it fights itself (one copy on each
  side), as the game allows when you register the same OKE on both teams.
