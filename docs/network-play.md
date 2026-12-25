# Network Play and Transfer Data: research and plan

Status: research written 2026-12-11; the PRs below have been landing since (see
"Status" in section 7).
Everything below comes from the owner's decrypted EBOOT (strings read at their
addresses) and the Ghidra export, unless it says **guess** or **not traced**.
Addresses are Ghidra addresses (splat + 0x08804000). Nothing here has been tested on
Windows by me; the owner tests each PR on Windows.

The owner approved restoring the game's **own** Network Play between PCs (AGENTS.md
rule 5), with these limits: no anti-cheat or DRM work, no server run by us, no
accounts, data goes only to the other players' PCs.

## 1. What the game has: three separate network features

The game's source file names are in its assert strings, so the parts are easy to tell
apart:

| Feature | Where in the game | Game code | Group name |
|---|---|---|---|
| **Network Play** (title screen, 2-6 players, rooms, battles) | Title > Network Play | `src/net/net_*.cpp` (namespace `NET::`) + `src/product/net_play_*.cpp` (`CNetPlay*` classes), `controller4net.cpp` | `NETPLAY` (0x08c10020) |
| **Wireless team / OKE exchange** (2 PSPs, swap a team) | Team Formation > Transfer Team Data > **Wireless Connection** (`CTeamFormationMngr::beginModeTeamDataWireless`, string "Transfer Team Data using wireless communication.") and probably "Transfer OKE Data via wireless connection." (0x08be2a28, not traced) | older `src/product/net.cpp` (`CNet`, `g_pNet`) + `CNetModeMngr` / `CNetPTP` | `LOBBY` (`PTR_s_LOBBY_08c834d4`), product id `NPUH10188` |
| **Transfer Data** (files on the memory stick, swapped by the players) | Team Trade Folder, Transfer Match Data, Replay Data | `CExportTeamData`, `CMatchFileWnd`, `CReplayFileWnd` | none (files) |

Matchmaking greys out Change Match Name and Transfer while an ad hoc session is open
(string 0xC2 "Can't use during wireless play."), see [matchmaking.md](matchmaking.md).

## 2. The PSP network calls the game makes

The port already has a logging stub for each of these in `src/platform/net.c` (they
return 0 and are never reached, because the port's screens are hand-written C and
nothing calls them). List made by scanning the export for calls to each import thunk.

### Start-up and shut-down

| Call | Where | Arguments |
|---|---|---|
| `sceUtilityLoadModule` x2 | `CNet::Init` `FUN_08969924` | modules from `DAT_08c834d8` (the net and adhoc modules) |
| `sceNetInit` | `CNet::Init`; NET core `FUN_08b036d0` | `(0x20000, 0x20, 0, 0x20, 0)` (CNet); NET core from its attribute table at `0x08c10000`: `(0x40000, 0x1E, 0, 0x1E, 0)` |
| `sceNetAdhocInit` | `FUN_08969924`, `FUN_08af81e4` | none |
| `sceNetAdhocctlInit` | `FUN_08969924` `(0x2000, 0x30, product)`; `FUN_08af8214` `(0x1400, 0x1E, product)` | product = `NPUH10188` |
| `sceNetAdhocctlAddHandler` / `DelHandler` | `FUN_08969924` (handler `FUN_08968b44` = `_AdhocctlHandler`), `FUN_08b01b68` (handler `FUN_08b02cf8`, `NET::CAdhocctl::handlerAdhocctlEvent`) | events go to a mailbox (`NET::CMbx`) and are handled in the game's update, not in the callback |
| `sceWlanGetEtherAddr` | `FUN_08969924`, `FUN_08b037a8` | the PSP's MAC; it is each player's id everywhere below |
| `sceWlanGetSwitchState` | `FUN_08969d50`, `FUN_08969f0c`, `FUN_089de468` | "WLAN/WIRELESS switch is turned off." if 0 |
| `sceNetAdhocMatchingInit` | `FUN_0896a604` `(0x4000)`; `FUN_08af8ad4` | |
| `sceNetGetMallocStat`, `sceNetEtherNtostr`, `sceNetAdhocctlGetNameByAddr` | debug / names | |
| `...Term` (Matching, Adhocctl, Adhoc, Net) | `CNet::Term` `FUN_08969ac8`; NET `FUN_08af82fc`, `FUN_08af832c`, `FUN_08af8b04`, `FUN_08b03778` | |

### Joining a group (the PSP's "ad hoc network")

- Old `CNet` (wireless team exchange): `CNet::StateConnect` `FUN_08969bfc` calls
  `sceNetAdhocctlConnect("LOBBY")`, then `StateScanningP2P` / `StateConnectingP2P`
  (`FUN_0896a1b0`, `FUN_0896a29c`) use `sceNetAdhocctlScan`, `GetScanInfo`, `Join`,
  `GetState`, `GetPeerList`.
- Network Play (`NET::`): connects through the PSP's **system dialog**,
  `sceUtilityNetconfInitStart` (`FUN_08b25298`) with action 2 (connect), 4 (create)
  or 5 (join) (`FUN_08b248c8` / `FUN_08b248ec` / `FUN_08b24910`, called from
  `FUN_08b0325c` / `FUN_08b032b4` / `FUN_08b0330c`), group name at object +0x34,
  timeout at +0x3C. This is `CNetPlayGameMatchingMngr`'s
  `MODE_CONNECT_ADHOC_IBSS_PARENT` / `_CHILD` windows. State is read with
  `sceNetAdhocctlGetState` / `GetParameter` (`FUN_08b02934`, `FUN_08b03364`).

### Finding rooms: ad hoc matching

`sceNetAdhocMatchingCreate(mode, maxpeers, port, rxbuflen, hello, keepalive, initcount, rexmt, handler)`:

| Caller | Mode | Notes |
|---|---|---|
| `CNet::InitMatchingRoom` `FUN_0896a604` | 3 (P2P), 2 peers, port 2, 0x400, 1 s, 2 s, 60, 0.5 s | wireless team exchange; then `MatchingStart(id, 0x36, 0x2000, 0x36, 0, hello, len)` |
| NET `FUN_08af9e60` | 1 (host), maxpeers and port from the caller, timings from an attribute block | Network Play host ("Create Room") |
| NET `FUN_08afa084` | 2 (client), 16 peers | Network Play client ("Enter Room") |

The NET attribute block at `0x08c10000` (read from the EBOOT) has, after the
`NETPLAY` name, four PTP blocks (`0xB480`, 200, 300, 0, 10 twice; `0x5A40`, 200, 300,
0, 10 twice) and a matching block (`0x400`, hello 5000 ms, keepalive 10000 ms, 60,
rexmt 500 ms). **Guess**: buffer size, retransmit time in ms, retries.

The host advertises its room in the matching **hello** data
(`sceNetAdhocMatchingSetHelloOpt`, `FUN_08af98fc`): the client's room list is built
from `CNetPlayMessageMatchingHelloRecruitTeamNote` / `...RecruitMemberNote`
(`CNetPlayRecruitLobbyWnd::receiveRecruitTeamMessage` / `receiveRecruitMemberMessage`,
`CNetPlayRecruitRoomFactory::CreateTeamFromMessage` / `CreateMemberFromMessage`).
Joining = `sceNetAdhocMatchingSelectTarget`; refusing / leaving =
`CancelTarget(WithOpt)`, whose optional data carries a reason.

**Traced 2026-12-12 (PR 4): what a room and its hello note hold.** The room object
(`CNetPlayRecruitRoom`, getters `FUN_089ba834`-`FUN_089ba8d4`):

| Offset | What | Evidence |
|---|---|---|
| +0x18 | kind: 0 Team Recruitment, 1 Member Recruitment | `FUN_089ba8a4`: other players allowed 1 / 5 |
| +0x1C | 1 = High Speed room | `FUN_0898fb2c`: a PSP that can't do High Speed only accepts rooms with 0 |
| +0x20 | the host's user record | copied into the note |
| +0x24 | list of member user records (0x58 bytes each in the note) | |
| +0x34 | state 0..2: 1 after the matching context is made (`FUN_089ba7cc(room, 1)`), 2 when a given player (6-byte MAC compare) is reached; joinable only in state 1 with a free slot (`FUN_0898fbf0`) | |
| +0x38 | 8 bytes copied as one 64-bit value (**guess**: the host's MAC) | |
| +0x48 | a number compared with the note's +0x70 to find the room again (**guess**: a room id) | |

The hello note is that room serialised (`FUN_08986730` into a stream):
`FUN_089b3f38` for a member room (0x230-byte note: kind-specific word, host record,
state, the 8 bytes, the room number, member count, up to 6 member records) and
`FUN_089ca1f0` for a team room (0xD0 bytes: the same with one member record). The
port's own note carries the same fields in its own layout (`src/game/net/netplay_net.c`):
PCs only talk to PCs, so the PSP's byte layout isn't needed. The lobby's messages for a
room you can't enter (strings 0x26-0x29, 0x3A-0x3E of its table, chosen in the code
around `FUN_0898fbf0`) are for PR 5.

### Reliable data: PTP

`NET::CAdhocPtpContext` / `CAdhocPtpConnection` (`net_adhoc_ptp_connection.cpp`):
`sceNetAdhocPtpListen` (host, `FUN_08afbdb0`), `PtpOpen` + `PtpConnect` (client,
`FUN_08afaa58`, `FUN_08afacc0`), `PtpAccept` (`FUN_08afad94`), `PtpSend` / `PtpRecv`
non-blocking (`FUN_08afb2cc`), `PtpFlush`, `PtpClose`, `GetPtpStat`, and
`sceNetAdhocPollSocket` (`FUN_08b00484`, `FUN_08b00f34`). Messages are cut into
fixed-size chunks of `s_uiAdhocPtpPacketMss` bytes (`CAdhocPtpPacket::CalcPartsCount`,
`CAdhocPtpPacketChunk::SetChunkData`) and put back together on the other side.
`CNetPlayAdhocPtpSocketMulti` keeps one PTP link per client (the host has up to 5).

Used for: the room's registration messages (`CNetPlayMessageMatchingRecruitMember...`:
formation set requests, OKE deploy / remove, with OK / NG error codes), the team and
OKE data (`CNetPlayRecruitTransferCarnageHeartParent`, chunks of up to about 0xEE8
bytes), the host-to-client data replication (`CNetPlayDataServer::createObserver` /
`CNetPlayDataClient::createSubject`, by `NetPlayDataType`) and battle messages
(`CNetPlayBattleMessageParent`: pause, time-out, disconnect windows).

### Battle input: PDP (unreliable datagrams)

See section 4. `sceNetAdhocPdpCreate / Send / Recv / Delete` through a small wrapper
(`FUN_0896e5cc`, `FUN_0896e68c`, `FUN_0896e6f8` send, `FUN_0896e7b8` receive), port
**0x5A4 (1444)**, buffer 0x3000. The old `CNet` also has a PDP socket
(`FUN_08bbe9f8`).

## 3. The Network Play screens and flow

From the class names and their assert strings (`beginMode...` = one window each):

```
Title > Network Play  (load a Story or Battle save first)
  CNetPlayFlow / CNetPlayLobbyMngr          lobby: Enter Room / create a room
    MODE_ENTRANCE_ADHOC, MODE_ENTRANCE_MATCHING, EXIT_CANCEL / DECIDE / FAILED
    "Normal Room" / "High Speed Room", "Recruit Team" / "Recruit Member"
  CNetPlayGameFlow / CNetPlayGameMatchingMngr   connect: netconf dialog (IBSS parent /
    child), PTP connect (parent / child), "succeeded" / "failed" windows
  Team Recruitment (2 players)
    host:   CNetPlayRecruitTeamParentFlow / ParentMngr: Entrance, wait, PTP accept
    client: CNetPlayRecruitTeamChildFlow / ChildMngr: Entrance, Connect, FirstContact
    both:   CNetPlayRecruitTeamCardWnd (send / receive the Team Card), "Enter Registration"
  Member Recruitment (2-6 players, "Member Recruitment Team A / B")
    host:   CNetPlayRecruitMemberParentFlow / ParentMngr (entryUser by MAC)
    client: CNetPlayRecruitMemberChildFlow / ChildMngr (Entrance, Connect, Start)
    windows: PlateList (who's in), Formation(Cursor) (slots, a colour per user),
             Oke Parent / Child (deploy / remove OKEs; one manual OKE per player)
  CNetPlayScene: the session (roles ROLE_PARENT / ROLE_CHILD), owns the NET objects,
    the busy icon, the event dialog, "user disconnected" notices
  Battle menu (host only): CBattleTestMngr, CBattleMissionMngr, CBattleArenaMngr,
    CBattleSelectMngr, CMatchMakeMngr, CMatchMakeProgressMngr each have
    procPopUiSynchronizerMode()  -> CNetPlayUiSynchronizerModeParent / Child
  End: "End Wireless Play", "Wireless play has ended.", Story clear:
    "Completed Story Mode in Network Mode." + continue / return to title
```

How clients "see the host's screen": the client's whole controller port is switched
to a network controller (`CApplication::SetDefaultControllerPortToNetPlayChildController`,
back with `...ToDeviceController`), so the client runs the same menus driven by the
**host's** buttons, while `CNetPlayChildScreen` shows that the client is waiting, and
`CNetPlayUiPath` (Push / Pop of window names) plus the data replication keep both
sides on the same window. **Guess** on the exact split between "run the same menu from
the host's pad" and "copy the host's data": to be traced in PR 6.

Received teams go into a reserved range of team slots
(`CARNAGEHEART.GetExtTeamStart() + CRuntimeDataBase::ms_iNetPlayTeamStartOfs`, up to
`ms_iNetPlayTeamMax`), which is how they can be listed at the bottom of Select Team
with the network mark (`m_pPictureNetwork`) and dropped when the session ends.

Normal vs High Speed rooms: the strings say a PSP-1000 can't create or join a High
Speed room, and the two kinds never see each other's rooms. One thing in the code
depends on the session kind: `CNetworkControllerCenter::Initialize` uses an input
delay of 3 frames when `FUN_08981270(users) == 1`, otherwise 3 / 4 / 5 frames for 2,
3-4, 5-6 players. **Guess**: `1` is the High Speed room. If true, High Speed means
"less input delay" (the PSP-2000's faster CPU keeps up), not different gameplay.

### 3.1 The lobby, traced (2026-12-12, for PR 5a)

- **Texts**: `CNetPlayString::GetString` (`FUN_089d3574`) reads id 0-0xB8 from a
  pointer table at 0x08c83578 (ids 0xB3-0xB8 are unused runtime buffers). Groups:
  0x02-0x04 titles, 0x05-0x10 end and error messages, 0x11 / 0x18 "end?" confirms,
  0x12 the End Wireless Play key guide, 0x13-0x15 the lobby menu, 0x16 / 0x17 Normal /
  High Speed Room, 0x19 / 0x1A join confirms, 0x1B-0x21 refusals, 0x23-0x2D help
  lines, 0x2E-0x35 "no rooms" notes, 0x36-0x3E greyed-item and refusal notes,
  0x41-0x6D Team Recruitment room, 0x6E-0xAE Member Recruitment room, 0xB1 / 0xB2
  "player disconnected". The port reads them from EBOOT.elf, not from the repo.
- **Lobby menu** (mode 6, built around `FUN_08984xxx`, update `FUN_089839e8`): a
  `CTopMenuWnd` with Enter Room / Recruit Team / Recruit Member (0x13-0x15), help
  0x23-0x25. Enter Room is greyed with note 0x2E when there are no rooms; Recruit Team
  without a valid team (0x36); both Recruit items with a Story save (0x37 / 0x38).
  Circle: Enter Room -> room list (mode 7), Recruit Team -> mode 8, Recruit Member ->
  mode 9; both show a two-item list Normal Room / High Speed Room (High Speed greyed
  only on a PSP-1000), then leave the lobby to make the room (mode 3). Cross -> "End
  wireless play?" (0x18).
- **Room list** (mode 7, `CNetPlayRecruitLobbyWnd`, update `FUN_08983b34`): team rooms
  and member rooms are kept in two lists; panels 0xAE x 0x43 at x = 0x84 + 0xAE *
  column, y = 0x1A + 0x43 * row (cursor `FUN_089907cc`). Circle on a room: if the room
  can be entered (`FUN_0898fbf0`: room recruiting and not full) and its speed matches
  (`FUN_0898fb2c`) -> confirm 0x19 (team) / 0x1A (member) and remember the room number
  (+0x68); otherwise notice 0x1E (finished) / 0x1F (full) / 0x20 (team room without a
  valid team) / 0x21 (High Speed on a PSP-1000). Cross or an empty list -> back to the
  menu.
- **Room plates** (`FUN_0898e654`): the header picture `bf_tra_room` a / b (Team) or
  c / d (Member), "2" for High Speed, b / d when the host loaded Battle Data (user
  record +0x40; the pictures read "Story Mode" / "Battle Mode"); under it `bf_sw0c2`
  (0xAE wide, the name rows' height `FUN_0898e4f8`) and `bf_sw0b0` (0xC high); the
  host's name at (+4, +0x20) and one row per other seat 13 apart, in the game's colour
  0xB. A Team plate is 0x43 high, the list's row pitch.
- **Start-up notices** (`FUN_08984cd0` / `FUN_089841e4`): 0x1B (PSP-1000 only), 0x1C (no
  team with members) and 0x1D (a Story save whose step the scenario table at
  0x08c2a34c marks, or a lesson being taken) are shown one after another, then the
  lobby opens anyway; the menu greys what they rule out.
- **Flow objects**: `CNetPlayFlow` (makes the lobby, `FUN_0897bc80`), then the room's
  flow, then `CNetPlayGameFlow` / `CNetPlayGameMatchingMngr` (connect: entrance, IBSS
  parent / child, PTP parent / child, succeeded / failed windows).

### 3.2 The Team Recruitment room, traced (2026-12-12, for PR 5b)

`CNetPlayRecruitTeamParentMngr` (the host; init `FUN_089caf2c`, mode begin
`FUN_089c6e3c`, update `FUN_089c6fec`) and `CNetPlayRecruitTeamChildMngr` (the client;
the same screen, its own strings).

- **Windows**: a `CTopMenuWnd` (+0xa4) with Register Team / Enter Registration
  (0x41 / 0x42), help 0x5B / 0x5C (client 0x61 / 0x62); the key guide (+0x5C, part
  0xE0); two team cards, `CTeamDataWnd` type 5 sub-type 1 with no number: +0xa8, the
  host's team, at (0xBE, 0x10) and +0xac, the client's, at (0xBE, 0x79) (on the
  host's screen the lower card appears when a client comes in, `FUN_089cbc6c`); the
  team list +0xb0 (`FUN_08acdc38`, the same list as Select Team); a notice and a
  yes/no window (+0xb4 / +0xb8).
- **Items** (`FUN_089c96dc`, every frame): Enter Registration is greyed until the
  player's own card holds a team, with 0x67 (client 0x6B) "No opposing team is
  registered." (the game's text for this case). The client's item also waits for its
  transfer object (0x6C / 0x6D); the port has no such object.
- **Modes (host)**: 5 menu (cross: "Cancel team recruitment?" 0x43, mode 10; circle
  Register Team: mode 6; Enter Registration: "Enter team recruitment registration?"
  0x44, mode 0xB). 6 team list (`FUN_089c87e8`): circle runs the team rule check
  `FUN_08891fc8` with the rule set at +0x70; a failing team is refused with 0x56
  "Unedited team." when unused, else 0x57; an index out of 0-15 with 0x58; a good team
  goes into the card (`FUN_089be06c`) and the menu comes back. 0xB yes
  (`FUN_089c8e8c`): the user's state becomes 3 and the room is told, mode 7. 7 waiting
  (`FUN_089c8a08`): when the client's state is 6 (it entered too) -> mode 8 transfer
  (`FUN_089c7bb4` / `FUN_089c8b4c`, time-out notice 0x55 "Failed to start game."),
  9, then mode 2: the room ends and `CNetPlayGameFlow` takes over. Cross while
  waiting: "Cancel registering team recruitment?" (0x45, mode 0xC).
- **Help** (`FUN_089c99a4`): the item's help on the menu, 0x5D on the list; waiting
  0x5E (nobody in), 0x5F (the client hasn't entered), 0x60 "Preparing to start game..."
  (it has, and modes 8 / 9). Client: 0x63 list, 0x64 waiting, 0x65 when the host has
  entered. Ids 0x66-0x6D are drawn in the help window's red. Key guide
  (`FUN_089cbc6c`): 0x59 "#oCancel Entering Registration." while waiting, until the
  other player has entered.
- **Titles**: 0x03 "Recruit Team" on the menu, 0x41 on the list, 0x42 while waiting
  and transferring (`FUN_089c9c94`).

### 3.3 The Member Recruitment room, traced (2026-12-12, for PR 5c)

`CNetPlayRecruitMemberParentMngr` (the host; init `FUN_089b5430`, mode begin
`FUN_089b0c18`, update `FUN_089b0e04`) and its child manager (the client; the same
screen, its strings are the host's + 9).

- **Windows**: a `CTopMenuWnd` with Register Member / Enter Registration (0x6E / 0x6F),
  help 0x97 / 0x98 (client 0xA0 / 0xA1); the edit window (`FUN_089a0364`, 0xF2 x 0x7A
  at (0xC6, 0x1E)) with two teams of three slots: `CNetPlayRecruitMemberOkeParentWnd`
  (`FUN_089acf50`), 0x30 square, x = slot * 0x46 + 0x44, y = 5 for team 1 and 0x42
  for team 0, and a formation grid each at (6, 0xC) / (6, 0x49). Team 1 is "Member
  Recruitment Team A" (0x70), team 0 "Team B" (0x71). The players' window
  (`FUN_089b7f04`) at y 0xA3: plates 0x9D x 0x17, three a row, bf_tra_cap{b,g,o,p,r,y}
  (0x2B4-0x2B9, the "d" pictures 0x2BA-0x2BF once the player has entered,
  `FUN_089b9ce0`), the name at (+0x16, +4) in game colour 9 (0 once entered), lamps
  caplamp_r (0x2CC, Team A) / caplamp_b (0x2CD).
- **Modes (host)**: 5 menu (`FUN_089b269c`: cross asks 0x72 "cancel"; Register Member
  -> 6; Enter Registration asks 0x73 -> 0xD). 6 slots (`FUN_089b27b4`): circle on a
  free slot or one's own -> 8; square on one's own asks 0x75 "Unregister member?";
  triangle on one's own -> 7 (formation, while triangle is held); cross -> menu. 8 the
  card list (`FUN_089b6230`): circle runs the register check `FUN_089ae70c`.
  9 waiting (`FUN_089b29b4`): the host goes on to 10 / 11 (transfer) when everybody
  has entered (`FUN_089ba8dc`); cross asks 0x74. 0xC-0xF questions, 0x10-0x12 notices.
- **Register check** `FUN_089ae70c`, in this order: the player has entered (9);
  another player's OKE is in the slot (0); a blank card (4); load state over 2, that
  is 130 % or more (7); the team's body weight without this slot's old OKE plus the
  new one over 3 (5); a manual OKE when `FUN_089a2114` counts one already (6); else
  OK. Notices: 0 -> 0x88, 1 -> 0x89, 4 -> 0x8A, 5 -> 0x8B, 6 -> 0x8C, 7 -> 0x8D,
  8 -> 0x8E, else 0x8F. Taking an OKE out (`FUN_089aeb9c`): entered 5, empty 0, not
  one's own 2, else OK.
- **Items** (`FUN_089b37c8`): Enter Registration starts greyed with 0xA8 (nobody else
  in); after that it is usable, with help 0x98 when the player has an OKE in a slot,
  else 0xAB (client 0xAE).
- **Help** (≈ line 258100 of the export): the item's help on the menu; 0x99 on the
  slots (0x9A once the player has an OKE in one), 0x9B moving, 0x9C on the card list;
  waiting 0x5E (nobody else in), 0x9E, 0x60 when everybody has entered. Key guide
  (`FUN_089b6694`): 0x91 over one's own slot, 0x90 over a slot that can be chosen,
  0x92 while moving, 0x96 "Cancel Entering Registration." while waiting.

Not traced, guessed in the port: where the cursor starts (Team A's first slot), the
spot a new OKE takes (the team's first free one, as Register Member does), which
manual OKEs `FUN_089a2114` counts (the player's own in that team), where the
bf_tra_playket / playsel frames sit on a slot (measured from the pictures), and that
the players' OKEs travel as plain card data to the host, who keeps the slots.

### 3.4 After the room: the game flow and the Battle screen, traced (2026-12-12, for PR 6)

- **`CNetPlayGameFlow`** (constructor `FUN_0897cb7c`, update switch `FUN_0897ccac`):
  mode 0 starts `CNetPlayGameMatchingMngr` (`FUN_0898036c`, windows Entrance /
  Connect Ad hoc / Succeed / Failed: the PSP joining the battle's ad hoc group);
  mode 1 waits for it (result 2 -> mode 2, else mode 4 failure); mode 2
  (`FUN_0897d308`) reads the player's save kind from the game user record
  (`FUN_08981324`, +0x10: 1 Story, 2 Battle), sets the game's Story / Battle mode
  (`FUN_0889dc38`) and pushes **`CBattleSelectFlow`** (`FUN_0887f7c0`), the ordinary
  Battle screen (Test Program, Battle Arena, Matchmaking; Mission instead of
  Matchmaking on a Story save). A Story save on the host's side with network state 2
  goes another way first (`FUN_08ae0df0`, not traced). Mode 3 waits for that flow to
  end, then 5 / 6 leave; 4 is the failure path.
- **The network state** is a singleton (`DAT_08c8e46c`, `FUN_089d30e8`, 0x50 bytes):
  `FUN_089d297c` = Network Play is on, `+0x30` (`FUN_089d27b4`) = **2 host, 1 client**.
- **`CBattleSelectFlow`'s impl** (`FUN_0887fe8c`) makes a **UI synchroniser** at
  +0x11f4: offline `FUN_089d48f4` (does nothing), on the host
  `CNetPlayUiSynchronizerModeParent` (`FUN_089d5174`), on a client
  `CNetPlayUiSynchronizerModeChild` (`FUN_089d497c`); on a client it also makes the
  default controller the **NetPlayChildController** (`FUN_08805b5c`, object
  `FUN_08974a74`). That controller passes the pad through except while Network Play
  is on with the client state: then the buttons read as released and the sticks as
  centred (`FUN_08974e20` / `FUN_08974f44`), unless the client's own dialog is up
  (`FUN_0886205c`). **So a client's own buttons do nothing on the host's menus.**
- **Mode changes go through the synchroniser**: the flow's setMode (`FUN_08880a04`)
  only changes mode when the synchroniser is not a child. The parent's change
  (`FUN_089d5290`) sends a message carrying the UI path (`CNetPlayUiPath`, a stack of
  screen names), the old and new mode and a 0x104-byte block; the child
  (`FUN_089d4f44`, message type 0x44C) checks the path and the old mode match its own
  and then applies the new mode (or asks the host again). While a client waits for
  the host it shows the busy icon (`FUN_08b205a4`). Every screen of the Battle flow
  has its own synchroniser in the same way ("procPopUiSynchronizerMode").
- Also made at start-up (`FUN_08806960`, `CApplication::Start`):
  `CNetPlayChildScreen` (`FUN_089758b4`), `CNetPlayEventDialog`, the "player
  disconnected" announcement and the network busy icon.

- **Leaving**: when `CNetPlayGameFlow` ends, `CNetPlayFlow` goes on to mode 10
  (`FUN_0897c4b4`, the network shuts down) and 0xB (the flow ends): back to the title.
- **Texts** for this part (CNetPlayString): 0x05 / 0x06 "Wireless play has ended.
  Return to Title Screen.", 0x0B "Communication has been disconnected. ...", 0x0D
  "Disconnected from all players. ...", 0x11 "End network play and return to Title
  Screen?" (asked from the battle menu, `FUN_08879f38`), 0x12 "#oEnd Wireless Play",
  0xB1 "Player %s is disconnected.".
- The Battle Arena's result dialog has a network text of its own (`FUN_0880acec`, id
  0x28 with a Battle save in Network Play), so network battles are fought from the
  Battle screen's own screens (Battle Arena at least).

Not traced yet (Test Program: see 3.5): the 0x104-byte block's contents per screen; whether the Battle screen's cross
asks 0x11 (the port does: guess); the host's Story-save path (`FUN_08ae0df0`).

**In the port (PR 6a)**: `src/game/netplay_battle.c` runs the session after the room
(the lobby hands over when a room reports that everybody has entered) and is the
port's synchroniser: the host's Battle screen sends a small state block (the item
under the cursor, the question or notice open, its button) whenever it changes; a
client applies the newest one. `pad_set_released` is the NetPlayChildController.

### 3.5 The Test Program in Network Play, traced (2026-12-12, for PR 6b)

- **Battle Arena keeps its CPU opponents** in Network Play: its opponent list
  (`FUN_0880ed88`) only looks at the play mode. The screen with network rules is the
  **Test Program** (`CBattleTestMngr`), so that is where players' OKEs meet.
- Its synchroniser (+0xC8, made in `FUN_08827698`): offline `FUN_089d5904`, host
  `FUN_089d5a48`, client `FUN_089d59c0`, as the Battle screen's.
- **Select OKE to Test's cards** (`COkeCardSelectMngr` init `FUN_089e9618`, called
  from `beginModeMember` `FUN_08829970` with the network flag): the 32 cards, then 6
  network cards, then the 2 simulation OKEs. A network card's number has the network
  mark (`bf_neticon`, `COkeCardNumber` +0x118, drawn at (+0x18, +1) by
  `FUN_089e6a28` for cards 32-37).
- **Who owns a card**: `FUN_089815fc(users, card)` finds the user record whose card
  list (+0x28 count, +0x2C cards) holds it; a card of the network range with no user
  belongs to nobody; any other card is the own user's (`FUN_08981494`).
- **Register Member's checks** (`FUN_0882ae04`): offline a manual OKE can't go in when
  the other team has one (0x29); in Network Play only when the other team's manual
  OKE is the same player's (0x2A). `CTeamMemberCardListWnd::regist`'s team check uses
  the network path `FUN_088917c4`: a manual OKE's card twice, or two manual OKEs of one
  player, is code 7 (text 0x2A in Network Play, 0x28 offline).
- **Start Test's checks** (`FUN_088241fc`, the help of item 5): 0x51 / 0x50 invalid,
  0x53 / 0x52 too heavy, 0x55 / 0x54 no OKEs, then `FUN_08827008`: offline more than
  one manual OKE (0x56), in Network Play a manual OKE's card on both teams or two of
  one player (0x57), then 0x59 / 0x58 no leader.

Not traced: how the host's own 32 cards would reach the other PCs (probably with the
battle's start, PR 7). The port lists only the room's OKEs and the simulation OKEs,
which every PC has.

**In the port (PR 6b)**: the host runs the Test Program as offline and sends the
whole screen state (stack, cursors, settings, battle teams, Register Member, help
line) in its block; a client applies it and draws (`net_apply` in `battle_menu.c`).
The save's battle teams and Test Program settings are kept aside for Network Play
(`savedata_test_keep`) and put back at its end. The room's OKEs get their owners at
the hand-over (`savedata_net_card_set_owner`). "Start battle?" yes: a port notice
until PR 7.

### 3.6 Battle Arena and Matchmaking in Network Play, traced (2026-12-12, for PR 6c)

- `CBattleArenaMngr` (init `FUN_088088b4`) makes a UI synchroniser at +0x1214 like the
  other screens; its opponent list stays the CPU opponents (`FUN_0880ed88`, section
  3.5).
- **Select Team** (`FUN_0880a51c`): the count is `FUN_088845c4`, 16, or 16 + 2 in
  Network Play (`FUN_08886104` = `FUN_089d297c`); entry t is usable by
  `FUN_08884608`: the save's teams below ExtTeamStart (0x10, `FUN_0889ec20`), and the
  two network teams 0x10 / 0x11 while Network Play is on. So the host may pick its own
  team or a room's team.
- The win dialog (`FUN_0880acec`) uses arena text 0x28 instead of 0x27 with a Battle
  save in Network Play: "... (What you earn in communication play won't be saved.)".
- `CMatchMakeMngr` (init `FUN_08947a4c`) has its synchroniser at +0x12b4; a match
  card's entries may be network teams (`CMatchMakeTeamDataBase` `FUN_08945dd0`,
  `MATCHMAKE::UpdateResult` `FUN_0895d4fc` check team < ExtTeamStart + 2). Its
  synchroniser is made like the Battle screen's (`FUN_08947a4c`: offline
  `FUN_089d48f4`, host `FUN_089d5174`, client `FUN_089d497c`, by `FUN_089d27b4`).

**In the port (PR 6c)**: the Battle Arena opens on every PC from the host's Battle
screen; its state (opponent, list cursor, chosen team, team cursor, the host's
opponent range) goes in the host's block; Select Team lists the two room teams;
"Start Battle Arena?" yes starts the arena battle on every PC (PR 7a's start).

**In the port (S3, Matchmaking in Network Play, 2026-12-12)**: the host runs
Matchmaking as offline; `matchmake.c` puts its screen state and the whole Match Card
block in a block of its own (message 0x0707, sent when it changes, again when a
client asks); a client writes the cards into its save block and opens the host's
screen (`matchmake_net_apply`). The save's cards are kept aside on every PC while
Network Play lasts (`matchmake_net_begin` / `_end`) and the host's are used with their
entries cleared, because Select Team lists only the room's two teams (owner's choice,
as the arena). Start Match: each PC runs the schedule itself (`match_progress.c`); the
host builds each battle and sends it with PR 7a's start, every PC records the same
result after the lockstep battle, and a client follows the host's Change Battle
Card. Change Match Name and Transfer are greyed with 0xC2, as the game does.

## 4. How battles stay in sync

**Real** (from `controller4net.cpp`, `FUN_088af9c0` to `FUN_088b1db8`):

- It is **input lockstep**, like the replays: every PSP runs the whole battle itself
  and only the **pads** travel. Nothing in this code sends positions or HP.
- `CNetworkControllerCenter` has one `CPort` per player (up to 6). Each frame, the
  local pad (`CController::SBalkData`: buttons, stick x / y, two flags) is stamped
  with a frame number and sent. The battle advances one frame only when every live
  port has that frame (`CanProgress` `FUN_088afc70`, `Progress` `FUN_088afdc8`).
- Input delay: 3, 4 or 5 frames (see above); each packet carries the last
  `2 x delay + 1` frames (up to 11) so a lost datagram is covered by the next one.
- The 0x38-byte packet (`FUN_088b19a4` builds, `FUN_088b1908` reads): +0 frame
  number, +4 up to 11 entries of 4 bytes (buttons packed: 6 + 2 + 2 bits, then stick x,
  stick y, flags in bits 2-3), +0x30 the sender's port, +0x31 entry count, +0x32 the
  host's "alive" bitmask, +0x34 a 16-bit checksum (`FUN_088b0bb0`). Sent to every
  peer's MAC on PDP port 1444 (`FUN_088b10f8`), re-sent on a growing timer (table at
  `0x08be19d8`, up to step 7) until new input replaces it.
- Overlapping history in two packets must agree (`FUN_088b1808`); if not, or if a
  packet jumps too far ahead, that port is flagged broken (+0x24).
- Disconnect: the host drops a client whose last packet is older than a limit
  (`DisconnectChildPort` `FUN_088b0230`), clears its bit in the alive mask and tells
  everyone through that mask; that client's OKE stops getting input
  (`FUN_0896eee8`). Messages: "User is disconnected.", "Disconnected from all players.",
  "Communication has been disconnected." and the battle's time-out / pause windows
  (`CNetBattleTimeOutInfoWnd`, `CNetBattlePauseInfoWnd`, `CNetBattleMessageWnd`).
  `CBattleSceneMngr::UpdateModeConfirmDisconnect`: "When you exit the battle, you'll
  leave the room."
- `CBattleScene::ControllerSetup4NetworkPlay` gives each player's manual OKE the
  network controller of that player's port (single play uses
  `ControllerSetup4SinglePlay`). Program OKEs just run their chips.

So the battle is meant to be **fully deterministic from the inputs and the seed**.
The replay's per-second records (HP, position, angles; see `replay-port`) are not
sent over the network; **guess**: they are for the replay's display and seeking, not a
drift fix.

**What this means for the port.** Two PCs only stay in sync if they run *exactly* the
same simulation:

1. Both must run the **same port build** (a different build = different stand-ins =
   desync). The session handshake must compare a build id and refuse a mismatch.
2. The port's battle today steps at **Normal speed with the real frame length**
   (`battle.c`, `battle_speed_steps`), which differs between PCs. Network battles must
   use a **fixed step**, the same on every PC.
3. Floating point: the build uses SSE2 (`-msse2 -mfpmath=sse`), so the same exe gives
   the same results on Intel and AMD. Anything that reads the clock, threads or
   uninitialised memory inside `battle_sim_step` would break it: needs an audit and a
   test (two runs of the same inputs must give the same state hash every frame).
   **Traced 2026-12-12 (PR 2):** the PSP doesn't use a fixed step either. Its main
   loop gives every update the frame's length in vblanks / 60 (usually 2/60 s at 30
   fps), and CBattleScene's update (`FUN_08864c64`) in a network battle skips the
   step while `CanProgress` (`FUN_088afc70`) says a player's pad hasn't arrived, else
   steps once with that frame length. The PSPs stay alike because they all run at 30
   fps. The port's network battles use `--fixed-step`'s 1/30 s step
   ([mod-features/fixed-battle-step.md](mod-features/fixed-battle-step.md)).
4. The port adds a **per-second state hash** exchange (not in the game) to *detect* a
   desync and stop with a clear message, instead of two players silently watching
   different battles.

### 4.1 Pause and the battle menu in a network battle, traced (2026-12-12, for PR 7b)

- Each frame's entry in the pad packet carries two more bytes (+4 / +5, written by
  `FUN_088b16ac` from the controller centre's +0x20 / +0x24, read by `FUN_088b1404`):
  the **pause** flag and the **battle menu** flag.
- START (`FUN_08863fc4`, network branch): with no request on its way, it sets this
  PC's pause flag (`FUN_088b00b8(.., 1)`, +0xd4bb0 marks the request); while paused it
  clears it (+0xd4bb4). The pause starts / ends only when this PC's own flag for the
  frame being stepped comes back (`FUN_088b003c(.., 1)` gives `param_3`), so it is
  stamped `delay` frames ahead like the pad.
- SELECT (`FUN_088620b8`, network branch): the same with the menu flag
  (`FUN_088b00c0`, +0xd4bb8 / +0xd4bbc); in the menu SELECT or cross clears it; the
  menu (`CBattleSceneMngr` mode 1, `FUN_0882cb5c` / `FUN_0882e6b8`) opens / closes when
  the own flag comes back (`FUN_088b003c(.., 2)`). No request while the battle fades
  (+0xd4b64).
- `CBattleScene` update (`FUN_08864c64`): when any live port's frame has either flag
  (`FUN_088afe58(.., 3)`) the lockstep frame still passes (`FUN_088afdc8`) but the
  battle doesn't step, so every PC freezes on the same frame.
- The other players see `CNetBattlePauseInfoWnd` (net_info_wnd.cpp; HUD update
  `FUN_08916a2c`, `FUN_08862320` / `FUN_088b00c8` with `FUN_088aff44`, which leaves
  this PC's port out): at (0xF0, 0x70), CBattleDisplayString 0x4C "Viewing the menu."
  when another port has the menu flag, else 0x4D "Paused" for the pause flag (ids from
  0x08c04fcc), hidden when neither. Drawn from `bs_tsu_winall` (picture 0x3F) in three
  parts (`FUN_0896bab0`), width text + 0x2A (at least 0xA0, `FUN_0896bed0`), text
  12 px colour 0xFF80684C; comes in in 0.15 s (y -1 to 0, alpha up), goes out in
  0.25 s (y to 4, alpha down).
- The menu's rows in a network battle: CBattleScene +0xd4b60 is "network battle"
  (`FUN_0887486c`: Network Play on and not a replay), and `FUN_0882c210` then keeps
  mask 0x107F: Camera, Radar, Radar Level, Time, OKE Information, the two warning rows
  and Notes. No Software / Counter display, Battle Speed, Restart, End or Quit: a
  network battle runs to its end.
- `CNetBattleTimeOutInfoWnd` (text 3, 0x4E "Waiting for the host to return...") is
  used after the battle (`FUN_08879d94`, the result's return), not inside it; the
  strings 0x4F-0x53 and 0x55 / 0x56 belong to that return and to the Battle screen.

## 5. Team / OKE packing between players

**Real**: OKE and team data travel over PTP in chunks (`CNetPlayRecruitTransferCarnageHeartParent::updateNet`,
types checked, "invalid data type = %d"). The file format the game already uses for a
team, `CExportTeamData` (0x5FC0 bytes: "CETD", the team card, its three OKE cards,
version "0.0.44", byte sum), is in `team_trade.c`. **Not traced**: whether the
network sends that same block or its own stream (`CStreamIn` / `CStreamVariableDataHolder`
are used for `CNetPlayRecruitUser`). To be traced in PR 5 before writing that code;
the port will reuse `team_trade_export` / `install` if they match.

### 5.1 Team Formation's Wireless Connection, traced (2026-12-12, for PR 8)

`CTeamFormationMngr::beginModeTeamDataWireless` (FUN_08ac204c) makes **CNetModeMngr**
(0x62E0 bytes, ctor FUN_089d7540) at +0x848 and switches Team Formation to mode 0xD.
Its update is FUN_089d7f8c. It runs on the old `CNet` (FUN_08969618 gets it, state
FUN_08968d18) and, for the data, `CNetPTP` (FUN_089ddd38, state FUN_089dddd8).

Two modes (FUN_089d5fc8 / FUN_089d5f98):

- **0, the matching room** (draw FUN_089d9d90): `bm_cwind0` (part 4) at (2, 0x2A) with
  "Sender" (string table 0x08c7a6b0 id 0x3B) at (0x42, 0x2C); the player's card
  `bf_fwd_playa` + `bf_fwd_dwn` 0xF below (drawPlayerCard FUN_089d6b08) at (2, 0x3E),
  the name at (0x2A, 0x50) in 0xFF80684C. In the room (+0x36): "Receiver" (0x3C) on
  part 4 at (0xF2, 2), five `bf_fwd_playe` cards at (0xF2, 0x16 + 0x28 i), the others'
  names at (0x11A, card + 0x12), the cursor window +0x60D0 (`lc_cur`, 0xD3 x 0x24),
  and "Players n / 5" (0x3D, 0x3E) on part 4 at (2, 0x86). Help: "Select a player to
  send data to." or "Other players aren't connected to the matching room.".
- **1, the exchange** (FUN_089da3a0; sender FUN_089dab9c, receiver FUN_089dc21c,
  chosen by FUN_08968d48): the title "Sender" / "Receiver" on part 4 at (2, 0x1B)
  (FUN_089d5fe0) and Team Formation's team card list (FUN_08acfde8 at (0xBE, 0x10)).

CNet's states as mode 0 reads them, with the dialogs it opens (+0x54; CDialogWnd type
0 yes/no, 1 OK, 2 no buttons; texts are the 35 pointers at 0x08c83c28):

| State | Dialog |
|---|---|
| 1 | "Connecting... Please wait." (no buttons) |
| 5 | none: the room. Up / down move over the others (FUN_08968d50), circle asks one (FUN_08968e60, a 0x2C-byte hello with the player's name), the error sound when the player has no team of their own (+0x40, status 1), cross leaves (FUN_08968e20) |
| 6 | sender: "Checking data sent to %s..." (no buttons, guide "#oCancel", 10 s at +0x38); cross FUN_08968f14 |
| 7 | receiver: "Receive %s's data?" (yes / no, 10 s); yes FUN_08968f60, no FUN_08968fd4 |
| 8 | the refusals of FUN_08968dfc: declined / "Communicating with other players..." / not waiting / communication error / "Sender is not registered in the receiver's matching room" |
| 10 | "Send request has been canceled." |
| 0xD, 0xE | "Preparing to exchange data..." |
| 0xF | CNetPTP made; when it is up, mode 1 |
| 0x12 | the communication errors (WLAN switch, unable to connect) |
| -1, 4 | Wireless Connection ends |

The exchange's packets are 0x6000-byte buffers whose first word is the type
(PACKET_TYPE_*): **1** the sender starts, **2** the sender leaves, **3** the data (the
team card 0x340 bytes, then its OKE cards 0x1EC0 each: MakeSendPacket FUN_089d66cc),
**4** the receiver is finished. The sender picks one of its own teams (status 1),
"Send the selected team?" (on No), sends 1 then 3, "Finished sending." and waits for
4 ("Receiver selecting where to install..."), then picks again; cross sends 2. The
receiver waits ("Sender selecting a team..."), checks the data (checkData FUN_089d6f0c:
1 no team card free, 2 not enough OKE cards, 3 bad, with "Failed to install data..."
texts), asks "Finished receiving. Install the received data?", installs
(DataCarryIn FUN_089d6910 -> FUN_08839420, the first free cards), "Data installed.",
sends 4 and waits again. "Sender disconnected." on packet 2.

**The port** (PR 8): `src/game/team_wireless.c` (the screens) on
`src/game/net/team_swap.c` (the matching room and the link, the port's own
messages). Every PC on the screen listens on the game port (or the next free one) and
announces itself on the LAN port; the others heard are the room, at most 5. The data
is the team file (`team_trade_export`, installed by `team_trade_import`), the same
team card and OKE cards as the game's packet 3 with the team file's header and sum.
Differences: no progress window (a team file arrives at once on a PC), the dock
window +0x60CC isn't drawn (its place isn't known), the slide-in isn't ported.

## 6. Transfer Data in the port today

| What | Game | Port |
|---|---|---|
| Team Data: Team Trade Folder, Import / Export | `CExportTeamData`, `TEAMx.CHE`-style files | **ported** (`team_trade.c`, `team_menu.c`, `SAVE_TEAM`) |
| Team Data: From Save Data | | **ported** |
| Team Data: **Wireless Connection** | old `CNet` (LOBBY) | **not ported**, logged |
| Match Data: Transfer Match Data > Import / Export / Export Results | `CMatchFileWnd` | **ported** (PR 1, 2026-12-11: `match_export.c`, `MATCH` / `RATE` folders; see docs/matchmaking.md) |
| Replay Data: save / load `REPL<n>.CHE` in Replay Data folders | `CReplayFileWnd` | **ported**, but the file holds the **port's own** record (setup, seed, per-step dt and pad), not the game's; a PSP replay can't be played and the other way round |

The files live under the port's save folder (`data/saves/` beside the exe, laid out
like a memory stick's `PSP/SAVEDATA`), so "swap the files by email" already works for
teams, Match Cards and replays:

| Data | Folder under `data/saves/` | Files |
|---|---|---|
| Team Data | `ULJM05698TEAM/` | `TEAM<n>.CHE` |
| Match Cards | `ULJM05698MATCH/` | `<NAME>.CHE` (default `MATC<n>`) |
| Rating results | `ULJM05698RATE/` | `<NAME>.CHE` (default `RATE<n>`) |
| Replays | `ULJM05698REPLAY<n>/` | `REPL<n>.CHE` |

To give a Match Card to a friend: Export it, send them the `.CHE` file, they put it in
their own `ULJM05698MATCH/` folder (make it if it isn't there) and Import it.

The debug menu's SYSTEM > ADHOC test (2026-12-25) doesn't use this stack: it has its
own small stand-in, `src/platform/net/adhoc_lan.c` (a named group of copies of the port
on UDP port 47102, PDP datagrams by port, matching hellos), because the test calls the
library's lowest layer (PDP sockets) directly. See
[debug-menu.md](mod-features/debug-menu.md#system--adhoc).

## 7. Plan

### The approach, and where I disagree with the suggested one

The suggestion was: reimplement the PSP ad hoc calls in the platform layer so the
game's own network code runs unchanged. **That does not fit this port.** The port
doesn't run the game's MIPS code: every screen and the battle are hand-written C
(`src/game/`). Filling in `sceNetAdhoc*` in `src/platform/net.c` would give nothing to
call them. What does fit:

1. **Transport** (`src/platform/net/`, new, independent of the game): ENet (MIT) over
   UDP. Connect / accept, a reliable channel (for what the game sends over PTP), an
   unreliable channel (for what it sends over PDP), LAN discovery by UDP broadcast, and
   connect by IP address. Peers are named by a 6-byte id generated once per install
   (stands in for the PSP's MAC). Knows nothing about Carnage Heart, so a later
   PC-native online mode can reuse it.
2. **The game's NET library, hand-written** (`src/game/net/`): the same objects and
   behaviour as `NET::CAdhocctl`, `CAdhocMatchingCore` / `Room` (hello notes, select /
   cancel target), `CAdhocPtpContext` (chunked reliable messages) and the PDP controller
   packets, on top of the transport. Written against the game's semantics, so the
   screens above it can follow the game closely.
3. **The Network Play screens and battle sync, hand-written** (`src/game/netplay_*.c`),
   following the `CNetPlay*` classes and `controller4net.cpp`, like every other screen.

The `sceNet*` stubs in `src/platform/net.c` stay as they are.

### Finding players, ports and the firewall

- LAN: the host broadcasts its room on the local network every second (the game's
  hello); clients list the rooms they hear. Proposal: discovery on **UDP 47101**,
  game traffic on **UDP 47100** (both changeable on the F1 page).
- Internet: "Connect by IP address" (the host's public IP; the host forwards UDP 47100
  on the router), or a virtual LAN app. ZeroTier and Radmin VPN make PCs look like one
  network, so discovery should work there; Tailscale does not pass broadcasts, so use
  Connect by IP with the other PC's Tailscale address. **Not tested**: all three.
- Windows Firewall asks once, the first time the exe opens its network port: tick
  **Private networks**, click **Allow access**.

### Talking to PPSSPP

**Not realistic, and I don't recommend it.** PPSSPP's ad hoc needs its own matching
server protocol and port mapping, and every packet would have to match the PSP's byte
for byte. Even then, a battle would desync at once: the port's battle is a rewrite with
stand-ins, not the PSP's code, so the same inputs don't give the same battle. Rooms and
team swapping could in theory work; battles can't.

### Normal and High Speed rooms on PC

Recommendation: show both exactly as the game does, keep them separate (a Normal room
can't see a High Speed one), never show the PSP-1000 refusals, and if PR 7 confirms
High Speed = shorter input delay, keep that difference (it suits a LAN; Normal suits
the internet).

### PR breakdown (each its own branch; nothing merged without the owner's OK)

1. **Transfer Match Data** (offline, small): `CMatchFileWnd` Import / Export / Export
   Results as `.CHE` files in the Match Data folders, like the Team Trade Folder; plus
   a short "where are my files" section in the docs. Test: export, import into a fresh
   save, compare.
2. **Fixed-step, deterministic battles** (offline, no network): a fixed step length for
   battles (used by network battles; optional for single play), a battle state hash,
   and a test that runs the same battle and inputs twice (and in two processes) and
   compares the hash every frame. This is the foundation; if it can't be made
   deterministic, live battles stop here and I write it up in STATUS.md.
3. **Transport**: ENet (fetched per file like ImGui, licence notice added),
   `src/platform/net/`, LAN discovery, direct IP, F1 **Network** page (player name,
   port, last IP), `settings.ini` keys, a ctest that starts two (up to six) processes
   on localhost which find each other and swap reliable and unreliable packets, and
   `docs/mod-features/network-play-pc.md`.
4. **The game's NET layer**: matching rooms with hello notes, select / cancel, chunked
   reliable messages, PDP-style controller packets; ctest with two processes.
5. **Network Play screens**: Title > Network Play > load save, lobby, Normal / High
   Speed, Create / Enter Room, room list, Team Recruitment (team card exchange,
   Enter Registration), Member Recruitment (slots, formation, OKE deploy, one manual
   OKE per player), the waiting, error and exit windows, circle to leave. Cloud test:
   two instances side by side, screenshots of both.
6. **Session battle menu**: host-controlled menus (UI synchroniser), Test Program /
   Mission / Battle Arena / Matchmaking per save kind, exchanged teams at the bottom of
   Select Team with the network mark, received data deleted at the end.
7. **Live battles**: the lockstep controller centre (delay, redundant packets,
   checksums, time-outs), each player's manual OKE driven by that player, pause /
   time-out / disconnect windows, the desync hash check.
8. **Optional, later**: Team Formation's Wireless Connection (the old 2-player team
   swap), reusing PRs 3-4.


### Status

- PR 1 (Transfer Match Data): merged, PR 118.
- PR 2 (fixed-step battles): merged, PR 120. Windows-to-Windows deterministic;
  Windows and Linux differed in the last bits of the maths library; the port now
  has its own maths functions (src/game/dmath.c, README known gap, 2026-12-13).
- PR 3 (transport + F1 Network page): merged, PR 121. User guide:
  [mod-features/network-play-pc.md](mod-features/network-play-pc.md).
- PR 4 (the game's network layer: rooms, joining, messages, pad packets): merged, PR 122.
- PR 5 (screens) is split in three: 5a the lobby (merged, PR 123, section 3.1), 5b
  the Team Recruitment room (merged, PR 124, section 3.2), 5c the Member Recruitment
  room (merged, PR 125, section 3.3).
- PR 6 (the Battle screen in Network Play, section 3.4) is split in three. 6a (done on
  the branch, not committed yet): the hand-over from both rooms, the Battle menu
  followed by the clients (`src/game/netplay_battle.c`, `battle_menu_start_net`), the
  end question and the notices: merged, PR 126. 6b the Test Program (section 3.5):
  merged, PR 127. 6c Battle Arena / Matchmaking.

- PR 7 (network battles) is split in two. 7a: the host's setup to every PC, input
  lockstep (`src/game/net/netplay_lockstep.c`), each manual OKE on its player's pad
  (`FUN_088656cc`), fixed steps, the port's desync check, back to the Test Program:
  merged, PR 128. 7b: the network battle's pause and battle menu (section 4.1):
  merged, PR 129.
- 6c: the Battle Arena in Network Play (section 3.6): merged, PR 130. Matchmaking in
  Network Play waits for its matches offline.
- PR 8 (done on the branch, not committed yet): Team Formation's Wireless Connection
  between PCs (section 5.1).

### What still needs tracing (done inside the PR that needs it)

Hello note layout (PR 4), registration message layout and the team / OKE transfer
format (PR 5), the UI synchroniser split (PR 6), what `FUN_08981270` reads and the
time-out values (PR 7), the game's battle step rate (PR 2, done: see section 4).
