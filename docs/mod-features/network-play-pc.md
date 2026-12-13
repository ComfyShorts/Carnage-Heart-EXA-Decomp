# Network Play between PCs: the lobby, the connection layer, the F1 Network page and the Wireless team swap

**Not in the original game in this form.** On the PSP, Network Play uses the PSP's own
ad hoc wireless. The port replaces that radio link with UDP over your network or the
internet, so PCs can play together. The game's own Network Play screens come one part
at a time (the plan is in [../network-play.md](../network-play.md)). This page covers
what is there now:

- the game's **Network Play lobby** (Title > Network Play): make a room, see the rooms
  on your network, enter one; plus the port's **Connect by Address**;
- Team Formation's **Wireless Connection** (send a team to another PC);
- the **Network** page in the F1 settings menu: your player name, the ports, the
  address you typed last, and a **connection check** that shows two PCs can reach
  each other.

Nothing is sent anywhere except to the other players' PCs. There is no server, no
account and no sign-in.

## The Network Play lobby (Title > Network Play)

This part is the game's own screen, with its own texts (read from your EBOOT.elf):

1. On the title, choose **Network Play**, then load a save (Story Data or Battle Data),
   as the game does.
2. The game may first tell you that you have no team with members (you can still
   enter Member Recruitment rooms), or that a Story save hasn't reached Chapter 14
   (then you can only enter rooms, not make them). Press **circle** (Enter on the
   keyboard) to go on.
3. The lobby menu:
   - **Enter Room**: the rooms other players have made on your network. It's greyed
     until one is heard. Team Recruitment rooms are on the left, Member Recruitment
     rooms on the right; **left / right** changes side, **up / down** picks a room,
     **circle** asks "Join ...?". A full or finished room, or a room made by another
     build of the port, is refused with a message.
   - **Recruit Team** (2 players) / **Recruit Member** (up to 6): choose **Normal Room**
     or **High Speed Room** and the room opens; the others see it in their Enter Room
     list. On the PSP a PSP-1000 can't use High Speed rooms; a PC always can, so both
     kinds are offered.
   - **cross**: "End wireless play?", Yes goes back to the title.
4. **Connect by Address** (the port's own, **triangle**; on the keyboard the key the
   guide at the bottom shows): joins the room of the PC whose address you typed last on
   the F1 Network page (Connect by IP address). Use it when the room doesn't show in
   the list, for example over the internet. **cross** stops a connection that doesn't
   answer.
5. In a **Member Recruitment** room you see the room screen described below.

## The Team Recruitment room

A Team Recruitment room is for two players, each with a team of their own. Both see
the same screen: the host's team card on top, the other player's below (the host
sees the lower card once someone has come in).

1. **Register Team**: your 16 teams, as on Select Team. **up / down** picks one,
   **circle** registers it. The game's team rules apply: a team that is unused, too
   heavy or has more than one manual OKE is refused ("Unedited team." /
   "Selected team is unavailable."). The team you register is sent to the other
   player and shows on your card on both screens. You can register another one
   until you enter registration. **cross** goes back to the menu.
2. **Enter Registration**: greyed until you have registered a team. Yes on
   "Enter team recruitment registration?" and you wait for the other player
   (the help at the bottom says what you are waiting for). **cross** while waiting
   asks "Cancel registering team recruitment?"; Yes goes back to the menu.
3. When both players have entered, the help says "Preparing to start game..." and
   both go on to the Battle screen (below).
4. **cross** on the menu leaves the room (the host closes it; the other player is
   told the room was disbanded). When the other player leaves, their card empties.

The team you register isn't changed or copied into your save: the other player's
team is only kept while you are in the room.

## The Member Recruitment room

A Member Recruitment room is for 2 to 6 players who make two teams together, Team A
(the upper row of three slots) and Team B (the lower row). Each player puts OKEs from
their own cards into free slots. Every player's cursor shows in their colour, and a
slot with an OKE has a frame in its owner's colour. The players' names are along the
bottom, with a lamp for each team they have an OKE in.

1. **Register Member**: the cursor goes onto the slots. **direction pad** moves it.
   - **circle** on a free slot (or your own) opens your OKE cards; **direction pad**
     picks one, **circle** puts it in the slot. The game refuses a blank card, an OKE
     that is 130 % loaded or more, a team that would be too heavy (team weight over 3:
     Hades counts 3, Nidhogg 2, the rest 1) and a second manual OKE of yours in a
     team. **cross** goes back to the slots.
   - **square** on your own OKE asks "Unregister member?" and takes it out.
   - **triangle** held on your own OKE: **direction pad** moves it on its team's
     formation grid (left of the row); let go of triangle to stop.
   - **cross** goes back to the menu.
2. **Enter Registration**: greyed until someone else is in the room. Yes on the
   question and you wait for the others; your name plate goes dark. **cross** while
   waiting cancels it.
3. When everybody has entered, the help says "Preparing to start game..." and
   everyone goes on to the Battle screen (below).
4. **cross** on the menu leaves the room (the host closes it). When a player leaves,
   their OKEs come out of the slots.

The OKEs you put in aren't changed or copied into your save: the room's two teams are
only kept while you are in the room.

## The Battle screen

When a room starts, every PC shows the Battle screen (Test Program, Battle Arena,
Matchmaking; Mission instead of Matchmaking for a player who loaded Story Data), as
the game does. **The PC that made the room drives it**; the others follow what it
does and their own buttons do nothing there.

- On the host: **up / down** moves the cursor (the others' cursors move with it).
  **circle** on **Test Program**, **Battle Arena** or **Matchmaking** opens it on
  every PC (see below). **cross** asks "End network play and return to Title Screen?"; Yes ends
  Network Play for everyone.
- On the others: a message says the host ended Network Play ("Wireless play has
  ended."); **circle** closes it and goes back to the title.
- When a player's game closes or the link drops, the host sees "Player ... is
  disconnected." (or "Disconnected from all players." when nobody is left, which ends
  Network Play); if the host goes, the others see "Communication has been
  disconnected." and go back to the title. Those messages take each PC's own
  buttons.

### The Battle Arena in Network Play

As in the game, the Battle Arena keeps its **computer opponents**: the players' team
fights the arena's opponent, and every PC runs the battle together.

- The host uses Select Opponent, Select Team and Start Battle Arena with the usual
  buttons; the other PCs show the same screens and cursors.
- **Select Team** lists **the teams brought to the room** (numbered 17 and 18, after
  the 16 saved teams). Your own saved teams aren't listed in Network Play (see
  Limits).
- A manual OKE in the team is driven by the player who brought it.
- Medals and Victory Points aren't given after an arena battle in the PC port yet
  (offline either); in the game, what you earn in Network Play isn't saved anyway.

### Matchmaking in Network Play

The host runs Matchmaking with the usual buttons (see
[matchmaking.md](../matchmaking.md)); every other PC shows the same screens, cards,
cursors and questions.

- **Select Team** lists **the teams brought to the room** only (the owner's choice
  for the PC port, as in the Battle Arena). So a card holds at most those two teams:
  a tournament is one battle, a Full League two.
- **Change Match Name** and **Transfer Match Data** are greyed: "Can't use during
  wireless play." (as the game).
- **Start Match** runs the match on every PC: the tournament tree or league table,
  the countdown (the host's), and each battle as a network battle (below). After each
  battle, every player presses **circle** on the result screen; the host's screen
  goes on.
- The host's saved Match Cards are used with their teams taken out, and **nothing
  changed on the cards during Network Play is kept**: the save's cards are put aside
  when Network Play starts and come back when it ends (port choice; the room's teams
  aren't in the save either). The other players' own cards are kept aside the same
  way.

### The Test Program in Network Play

This is where the players' OKEs meet, as in the game. The host uses the Test Program
with the usual buttons; every other PC shows the same screens, cursors and messages.

- **Select OKE to Test** (Enemy or Friend) lists **the OKEs brought to the room** (a
  small network mark next to their number) and the two simulation OKEs. Your own saved
  OKE cards aren't listed in Network Play (see Limits).
- A player may have **one manual OKE** (one using Button Input) in a team. A second
  one of the same player is refused, and Start Test says so when one player's manual
  OKEs are on both teams.
- Map, Map Size, Barricade, Test Time, Damage Settings and Conditions work as offline;
  the maps listed are the host's.
- **Start Test** asks "Start battle?". Yes starts the battle on every PC (see below).
- Your save's Test Program teams and settings aren't changed: they are put aside while
  Network Play runs and come back when it ends.

### Network battles

Every PC runs the whole battle itself and only the players' buttons travel between
them, as in the game ("input lockstep"). So the battle looks the same everywhere.

- A **manual OKE** (one using Button Input) is driven by the player who brought it to
  the room, with that player's own controller or keyboard. A manual simulation OKE is
  the host's. Program OKEs run their chips as always.
- Each PC's camera follows its own manual OKE when it has one.
- The battle always runs at Normal speed, in steps of 1/30 s (the
  [fixed battle step](fixed-battle-step.md)). If one PC is slower, or a message is
  late, the others wait for it, so a bad connection makes the battle pause briefly
  rather than drift apart.
- **START** pauses and **SELECT** opens the battle menu, as the game does in Network
  Play: the request travels with your pad, so the battle stops on the same frame on
  every PC, after a few frames' delay. While you are paused or in the menu, everyone's
  battle waits, and the other players see a small window, "Paused" or "Viewing the
  menu.". Press START again to go on; SELECT or cross closes the menu.
- The battle menu in a network battle has only the display rows (camera, radar,
  time, OKE information, the warnings, notes). There is no Battle Speed, Restart,
  End or Quit: a network battle runs to its end.
- After the result screen, each player presses **circle** and is back on the Test
  Program, where the host can set up the next battle.
- Port addition (not in the game): every second the PCs compare a fingerprint of the
  battle. If they ever differ, the battle stops with "The battle went out of step
  between the PCs, so it was stopped.". Please report it if you see that message.
- If a player's game closes during the battle, their OKE stops getting input and the
  battle goes on. If the host is the only one left, or the host goes, Network Play
  ends as on the Battle screen.

Team Formation's Wireless Connection is described below.

## Sending a team: Team Formation's Wireless Connection

The game's 2-player team swap (Team Formation > Transfer Team Data > **Wireless
Connection**) works between PCs on the same network. It's the game's own screen with
its own texts; only the radio link is replaced. It doesn't need a Network Play room.

1. On both PCs (Battle Data or Story Data with Team Formation open): **Team
   Formation > Transfer Team Data > Wireless Connection**. Each PC is now in the
   "matching room": your card on the left ("Sender"), the other PCs on this screen on
   the right ("Receiver", up to 5), "Players n / 5" below.
2. The player who sends: **up / down** picks a player, **circle** asks them. You need
   at least one team you made yourself (installed teams can't be sent on). "Checking
   data sent to ..." waits up to 10 seconds; **cross** cancels.
3. The player who receives sees "Receive ...'s data?". **Yes** goes on, **No** or 10
   seconds without an answer turns it down.
4. The sender's team list: **circle** on one of your own teams, then Yes on "Send the
   selected team?". "Finished sending." and you wait while the receiver installs it.
   Then you can send another team. **cross** goes back to the matching room.
5. The receiver gets "Finished receiving. Install the received data?". Yes installs it
   in the first free team card (and its OKEs in the first free OKE cards), as the
   Team Trade Folder's import does. The game refuses when there's no room ("There's no
   space in the team." / "...in the OKE card."). **cross** while waiting goes back to
   the matching room.
6. **cross** in the matching room leaves Wireless Connection. Save the game to keep a
   received team.

Ports: each PC listens on the **game port** from the F1 Network page (47100), or the
next free one when another copy on the same PC has it, and is found through the
"finding games" port (47101), like a Network Play room. Over the internet this screen
can't find the other PC (there is no Connect by Address here, as on the PSP).

Not like the PSP: there is no progress window (a team arrives at once), and the
counts window of Team Formation isn't shown on this screen.

## The F1 Network page

Open the settings menu (**F1**, or **START + SELECT** on a gamepad), then
**Settings > Network**.

| Setting | What it does | Default |
|---|---|---|
| Player name | The name the other players see (up to 32 bytes) | `Player` |
| This PC's address on your network | Read-only: what a friend on the same network types to reach you | |
| Game port | The UDP port the host receives players on | 47100 |
| Finding games on the local network | The UDP port hosts announce themselves on. All players must use the same number | 47101 |
| Default ports | Puts both ports back to 47100 / 47101 | |

They are saved in `settings.ini` under `[network]` (`name`, `port`, `lan_port`,
`last_address`) when the menu closes.

## The connection check

It checks that two (up to six) PCs can reach each other, before the game's Network
Play screens exist. **Keep the Network page open on every PC while checking**: the
check only runs while the page is on screen.

1. On the host PC: click **Host**. It says "waiting for players".
2. On each other PC, either:
   - click **Find games on the local network**. The host appears as a button with its
     name and address. Click it; or
   - type the host's address under **Connect by IP address** and click **Connect**.
     The address is remembered for next time.
3. When it works, both sides list each other with name, address and **ping**
   (round-trip time in milliseconds). "no answer" after about 5 seconds means the
   packets didn't get through. See "Problems" below.
4. Click **Stop** to end it.

## Playing on one network, or over the internet

- **Same network (LAN):** use Find games, or type the address the host's Network page
  shows.
- **Virtual LAN apps** make PCs over the internet look like one network. ZeroTier and
  Radmin VPN pass the "find games" broadcasts, so Find games should work. Tailscale
  doesn't pass broadcasts: type the host's Tailscale address instead. **Not tested**:
  all three.
- **Plain internet:** the host forwards **UDP port 47100** (the game port) on the
  router to the host PC, then tells the others their public address (a "what is my IP"
  website shows it). The others type it under Connect by IP address. Find games
  doesn't work over the internet.

## Your player id and the build check

- `settings.ini` `[network] id` is a random 12-digit number the port makes the first
  time you play online. It tells players with the same name apart (the PSP uses its
  wireless MAC address for this). Don't copy it to another PC: two players with one id
  would be mixed up. Delete the line to get a new one.
- Every PC in a session must run **the same build of the port**. Battles only stay in
  step when all PCs run exactly the same code. A room from another build shows as from
  another version, and joining it is refused. The build id is the git commit. A
  Windows PC and a Linux PC built from the same commit can play together: the battle
  maths (sine, cosine, angles, powers) is the port's own and gives the same bits on
  both, see [fixed-battle-step.md](fixed-battle-step.md). (Before this, each system's
  maths library rounded slightly differently and the battles drifted apart.)

## Problems

- **Windows Firewall:** the first time the port hosts or looks for games, Windows asks
  whether to allow it. Tick **Private networks** and click **Allow access**. If you
  clicked Cancel, allow `CarnageHeartEXA-PC.exe` in Windows Security > Firewall &
  network protection > Allow an app through firewall.
- **"UDP port 47100 is in use":** another program, or another copy of the game on this
  PC, is hosting on that port. Close it, or pick another game port. Every player must
  then use that port number.
- **Find games shows nothing:** both PCs must use the same "finding games" port, be on
  the same network, and have the firewall allowing the port. Connect by IP address
  works even when broadcasts are blocked.
- **Two copies on one PC:** one can host and the other connect to `127.0.0.1`. Find
  games works on one PC too.

## How it works (for the curious)

- `src/platform/net/pcnet.c`: the transport, on [ENet](https://github.com/lsalzman/enet)
  (MIT licence; `cmake/enet.cmake` downloads version 1.3.18 when the build is
  configured, and its licence goes into `licenses/` in the Windows package). Two
  channels: a reliable one (what the PSP sends over its PTP connections) and an
  unreliable one (what it sends over PDP, the battle pads). A host takes up to 5
  others, 6 players in all, like the PSP's ad hoc group. A client's connection carries
  a code, so the host refuses anything that isn't this port.
- LAN discovery: a host sends a short UDP broadcast on the "finding games" port once a
  second, plus a copy to `127.0.0.1`. Listeners share that port, so several copies on
  one PC can all listen.
- "This PC's address" asks the system which address it would use to reach the
  network. No packet is sent for that.
- `src/platform/net/net_check.c`: the connection check.

## Testing

- The lobby: three copies on one Linux PC in the cloud made a Member Recruitment room,
  two entered it, one left, and the host closed it (the others were told). Windows:
  **not tested**.
- The Member Recruitment room: two copies in the cloud put OKEs in Team A, both entered
  registration and reached the start message; in a second run the client left while
  the host waited and its OKE came out. `ctest -R team_rules` checks the register
  rules. Windows: **not tested**.

- Wireless Connection: two copies in the cloud found each other, one turned a request
  down, then one sent "Team 01" and the other installed it as team 4; the sender
  leaving reached the receiver ("Sender disconnected."). `ctest -R team_swap` runs the
  network part with three players in one process. Windows: **not tested**.
- `ctest -R pcnet` runs two tests:
  - `pcnet_players` starts six processes (one host, five clients) that find each other
    by LAN discovery and pass reliable and unreliable messages between them;
  - `pcnet_check` runs the connection check between two processes.
- Both pass in the cloud on Linux. On Windows, `chexa-pcnet-test.exe` (copied next to
  `SDL3.dll`) does the same: **not tested** yet. Two real PCs: **not tested** yet.

## Limits

- Matchmaking in Network Play lists only the room's two teams (the game also lists
  the host's saved teams), and changes to the host's Match Cards made during Network
  Play aren't kept.
- The Battle Arena's Select Team lists only the room's teams. In the game the host's
  16 saved teams are listed too; the PC port leaves them out because the other PCs
  don't have them (same as the Test Program's cards).
- In the arena's opponent list, each PC shows its own medals.
- A network battle isn't saved as a replay that plays back correctly yet (the replay
  keeps one pad; manual OKEs would stand still in it).
- Both PCs show the result from the Friend team's side ("you win" when Friend wins);
  whose side each player sees in the game isn't traced.
- In the Test Program, the game also lists the host's own saved OKE cards. The PC
  port lists only the OKEs brought to the room (and the simulation OKEs), because the
  other PCs don't have the host's cards. The numbers 33-40 the cards show there follow
  the game's list order; the simulation OKEs' 39 / 40 is a guess.
- The lobby's look (where the two room lists sit, the cursor frame) is worked out from
  the game's code without a PPSSPP screenshot to compare: it may differ a little.
- Connections aren't encrypted. They carry only game data (names, teams, button
  presses) between the players' PCs.
- IPv4 only, like ENet 1.3.
