# Flow 04 - the room, ready, and the match start

Read from the deployed client: `SAREVO/game/CShell.dll`, 3,973,120 bytes, md5
`5467eece716992ec2b609c45b88ea035`, image base `0x10000000`. The full `.text`
was disassembled and indexed by address, so every address below is a real
instruction in that binary, not an inference from the 2009 sources.

This flow picks up where `flows/02-channels.md` and `flows/03-rooms.md` stop:
the room list is up, the player is in a channel, and the next thing that has to
happen is a room, a ready, and a match.

## How a command is resolved

Two dispatch tables, both read mechanically:

- 101..301: byte table `0x1015a7b8` indexed by `cmd - 101`, then the dword at
  `0x1015a784 + group * 4`.
- 302..1002: byte table `0x1015ab10` indexed by `cmd - 302`, then the dword at
  `0x1015a848 + group * 4`.

Three commands never reach a table: the dispatcher compares them inline at
`0x1015555e` and jumps. 301 is one of them, which is why a table walk does not
find it and why it was missed for so long.

## The sequence that ends in a match

| # | who | packet | size | evidence |
| --- | --- | --- | --- | --- |
| 1 | server | **203** | 10 | handler `0x1015e820`: result +4, room count word +6, user count word +8 |
| 2 | server | **600** x roomCount, **502** x userCount | 4+2+1+11+1+1+nick+name | 600 handler `0x1015730a`; 502 is the user entry, see below |
| 3 | client | **606 / 610 / 608** | 24 / 70 / 4 | room join, create, quick join |
| 4 | server | **607** | 4+1+2+1+1+11 | handler `0x1015eab0`, requires state 1, success sets state 3 |
| 5 | client | **400** | 12 | ready; handler `0x10158160` requires state 3 |
| 6 | client | **403** | 4 | the captain starts the room (`CN_Start`) |
| 7 | server | **408** | 4+2+2+addr | handler `0x101582ba`, the host mandate |
| 8 | client | **409** | 8 | the host reports the port it is listening on |
| 9 | server | **301** | 4+4+1+1+2+addr | handler `0x10160ad0`, the match address |
| 10 | client | new TCP connection to the 301 address and port | | `0x100a2e20` -> connect |

## 203 is a promise, not a summary

The client stores the room count at `[client+0x1298]` (`0x1015e958`) and the
user count at `[client+0x1294]` (`0x1015e962`), decrements the first once per
600 (`0x101573e1`) and the second once per **502** (`0x10157510`), and only runs
the "list complete" path at `0x101521e0` when both are zero
(`0x101521e3`, `0x101521f0`).

**The user entry is 502, not 601.** Command 502 resolves through the dispatch
table to the case body at `0x101574d1`; 601 resolves to `0x10157400`, which is a
different, single-argument call. An earlier note in this repo said 601 carried
the user entry and that was wrong.

So the two counts must equal the number of 600 and 502 packets that follow,
exactly. One short and the list never opens. One extra and the counter goes
negative. A server that reports the lobby user count and then sends no 502 is
worse than one that reports zero.

**The rule, for every change to the join path: the two numbers in 203 are a
promise about the packets that follow and nothing else. Never send a user count
without that many 502s behind it, and never send a room count without that many
600s. A count with no packets is a hang, and a hang is worse than a wrong
screen: a wrong screen gets seen and fixed, a hang looks like a broken client
and costs a run to diagnose. The counts are also the only thing that can make
the client build the list, so a lobby that is genuinely empty is the one case
worth thinking about twice: it passes the counters with nothing to decrement
them, and the client is left holding a promise that nothing ever answers.**

## 600, one room

`+4` word room index, `+6` byte players in the room, `+7` the 11-byte option,
`+0x12` byte the host's net loss, `+0x13` byte nick length, `+0x14` the nick
followed by the room name, neither NUL-terminated, ending at
`+0x14 + byte[+0x13]` for the nick and at the packet length for the name.

The 2009 `Room.h` struct already has this field order. The only thing that made
it wrong was the option: 6 bytes in 2009, **11** in this build.

## 502, the user entry

Command 502's case body is at `0x101574d1`. It requires state 1
(`0x101574d1`..`0x101574d9`), passes twelve arguments to `0x1008aaa0`, then
decrements the user counter (`0x10157510`) and runs the list-complete check
(`0x10157525`). When the client is not in state 1 the counter is decremented
anyway and nothing is inserted, which is why a 502 sent at the wrong moment
loses an entry rather than stalling.

The twelve arguments, first to last (first is the last one pushed):

    +4 (dword), &+0x29 (nick string), +0xc, +0x10, &+0x52 (11-byte blob),
    +8 (byte), +0x14, +0x18, +0x1c, +0x20, +0x24, +0x28 (byte)

`0x1008aaa0` allocates a 0x68-byte object and stores them like this. The
argument numbers are the order the twelve are pushed in, first to last:

| argument | packet offset | object offset | how it is stored |
| --- | --- | --- | --- |
| 1 | +4 | +0x00 | dword (index) |
| 2 | +0x29 | +0x04 | copied as a NUL-terminated string (the nick) |
| 3 | +0xc | +0x48 | dword |
| 4 | +0x10 | +0x4c | dword |
| 5 | +0x52 | +0x2c | copied as a NUL-terminated string, 11 bytes |
| 6 | +8 | +0x44 | byte |
| 7 | +0x14 | +0x50 | dword |
| 8 | +0x18 | +0x54 | dword |
| 9 | +0x1c | +0x58 | dword |
| 10 | +0x20 | +0x60 | dword |
| 11 | +0x24 | +0x5c | dword |
| 12 | +0x28 | +0x64 | byte |

The string copies are at `0x1008ab80` (nick into +0x04) and `0x1008aba0` (the
11-byte string into +0x2c). The dword and byte stores run from `0x1008ab43` to
`0x1008ab78`. An earlier version of this table had the arguments shifted by one
and called the +0x52 field an option blob; it is a short string, and it is
copied with a string loop, so it has to be NUL-terminated.

The packet is at least `0x52 + 11` = 93 bytes. What each field means is **not** established by the binary: the mapping above is
where each value lands in the client's object, not what the client calls it.
Three things are known about the unnamed fields, and they are worth having:

- The item is a plain struct of 0x68 bytes with **no vtable**. It is created at
  `0x1008aaa0` and inserted into the container at `[screen+0x10a4]` by
  `0x1005b640`. Anything that walks that container is walking plain data.
- The five fields at `+0x50`, `+0x54`, `+0x58`, `+0x5c` and `+0x60` are
  **initialised to 0xffffffff**, and a copy routine at `0x1008da6a` clones each
  item keeping only index, nick, `+0x44`, `+0x48` and `+0x4c` and resetting
  those five to -1. A field that defaults to -1 and is dropped by a copy is a
  per-view selection (an id into something the view chooses), not a stored
  statistic: a counter would start at 0 and would be carried across.
- The 11 bytes at `+0x52` are a **string**, copied with the same unbounded
  string loop as the nick (`0x1008aba0`), so it must be NUL-terminated by the
  sender.

The meanings are established by **observation, not by reading the binary**: with
`ProbeUserFields` set, the server sends one extra 502 whose unnamed fields carry
sentinels (11, 22, 33, 44, 55, 66, 77 in the seven dwords, 6 in the byte at +8,
7 in the byte at +0x28, the string "MARK" at +0x52), and the helper captures the
client window when that packet is relayed, so one run shows which number is
drawn where. Until such a run is read, those fields are sent as zero.

**Do not send a user count in 203 until this is filled in.** Zero users and no
502 is consistent; a count with no packets is a hang.

## 400, ready

Handler `0x10158160` requires state 3, then calls `0x100a2280` with the dword
at `+4` and the byte at `+8`. `0x100a2280` sets that player's ready state in
the room list (`0x100a22bc` onwards). So `+4` is the player index and `+8` the
flag, which is the 2009 `NN_Ready` exactly.

The 2009 server refuses a ready from the captain on purpose (`OnReady::Execute`)
and the owner's rule says the same thing: only the joiner readies, the creator
starts. Keep that.

## 403, the start

`CN_Start`, 4 bytes, sent by the captain. The 2009 `OnStart::Execute` validates
that the sender is the captain and that the room is not already playing, then
refuses a one-player start with result `ALONE`. Both are correct and stay.

## 408, the host mandate

Handler `0x101582ba`. It reads a **word at +4** and a **NUL-terminated address
at +8**, logs `[NETWORK] MandateHost` (`0x1027c1a0`), and passes both to
`0x100a3080`, which logs `[START HOST-NEW]` plus game type, map index, kill
limit, round limit and time limit, and then continues into the match path.

The 2009 `SN_Host` is an empty struct, and in the 2009 server the send was
commented out entirely (`OnStart::castSuperPeer`). That is why no match ever
started: the client was never told where to go.

When the client is not in state 3 the same handler takes a different branch
(`0x1015833b`): it stashes the address and port on the client and logs
`[NETWORK] MandateHost`, to be used when the room is entered.

## After 408: the host start, and the two indices that are not the same number

408 lands in `CScreenRoom::StartHost` (`sa/ScreenRoom.cpp:1116`), which prints
`[START HOST-NEW]` and the dashed line and then calls `HandleLaunch`
(`ScreenRoom.cpp:1966`). HandleLaunch has exactly two ways to return false:

    if (!g_pClientMultiplayerMgr->SetupServerHost()) return LTFALSE;
    if (!LaunchGame()) return LTFALSE;

- `SetupServerHost` (`ClientMultiplayerMgr.cpp:302`) has one false return,
  `if (!UpdateNetClientData()) return false;`, and `UpdateNetClientData`
  (line 1157) is an assignment and `return true`. It cannot fail.
- `LaunchGame` (line 2000) is `if (!g_pMissionMgr->StartGameNew(m_RoomOption.nMapIndex)) return LTFALSE;`
  and `StartGameNew` (`MissionMgr.cpp:114`) fails when `GetLevelFromMission`
  returns NULL (no mission at that index) or when the level name is empty or
  will not load.

So a 409 with result 1 (FAIL) is always the mission lookup or the world, never
the local server setup. `CS_StartHostReply` (`Network.cpp:757`) sends
`m_byResult = bStarted ? SUCCESS(0) : FAIL(1)` and `m_nPort = GetHostPort()`,
so **0 in the 409 means the host started and 1 means it did not** - the
opposite of the obvious reading. The client also logs
`[NETWORK] Send StartHostReply  Started(%d)`.

**The preview and the load use two different indices.** The room screen fills
its map list in mission order, skipping empty missions, each entry carrying
`dwMapIndex = mission` (`ScreenRoom.cpp:265-290`). The list selection is set
from the room option (`ScreenRoom.cpp:1785`,
`SetSelectIndex(m_RoomOption.nMapIndex)`), the preview asks for
`GetMission(GetSelectIndex())` (line 1971), and the load asks for
`StartGameNew(m_RoomOption.nMapIndex)`. With a table that has no gaps those
are the same number, but they are two lookups and they can disagree. A
screenshot showing a map proves the *preview* lookup worked; it says nothing
about which index the load used, so it is not evidence that the match loaded.

## 301, the match address

This is the packet that was missing from every earlier flow, because it is not
in either dispatch table. The dispatcher compares the command inline:

    cmp eax, 0x12d      ; 301
    je  0x10155a78      ; push edi; call 0x10160ad0

Handler `0x10160ad0`:

- requires state 3 (`0x10160ae2`), and returns silently when the client is
  already joining or playing (`0x10160afb`, `0x10160b04`);
- reads spectator byte at `+8`, port word at `+0xa`, IP string at `+0xc`;
- logs `[NETWORK] StartGame IP(%s) Port(%d) Spectator(%d)` (`0x1027c220`);
- calls `0x100a2e20` with the address and port, which is the join path.

`+4` and `+6` are never read. The 2009 `Game::SN_Play` is
`{int host index, bool spectator, unsigned short port, char ip[17]}` - field for
field what this handler reads, so it needs no change.

## The second connection: the host serves, the joiners connect

This section corrects an earlier reading of this flow. Both 408 and 301 end in a
connect in the deployed binary (`0x100a3080` -> `0x100a2e20`), and the only
bind/listen in the DLL is the generic socket helper at `0x10238b60` /
`0x10238ca8`, which neither path reaches directly. That made it look as though
nothing ever hosts.

The 2009 client source in this repository (`source/Game/ClientShellDLL`) shows
what is behind those calls, and it is the same design:

- 408 is `SN_Host` -> `CNetwork::SC_StartHost`
  (`clientshellshared/Network.cpp:2101`) -> `g_pScreenRoom->StartHost()`: the
  host starts a local server and plays on it. The mandate path
  (`ProcessMandate`, `Network.cpp:2174`) shows the same shape:
  `SetMultiplayerData(..., "127.0.0.1", g_pLTClient->GetHostPort())`, then
  `InitNetworking`, `SetupMandateHost`, `StartClientServer`, then
  `GS_MANDATEHOST`. The host's own client then talks to `127.0.0.1` on the port
  it just bound - which is why the binary shows a connect and no bind at the
  packet handler: the bind is inside the engine's host start.
- 301 is `SN_Play` -> `SC_StartGame` (`Network.cpp:2130`) ->
  `g_pScreenRoom->StartGameAsClient(ip, port, spectator)`: a joiner connecting
  to that host.
- The host's real port comes back in 409: `CS_StartHostReply`
  (`Network.cpp:757-766`) sends `m_nPort = g_pLTClient->GetHostPort()`. The port
  in the deployed 408 is therefore a hint at most; the number the server must
  put in the 301 it sends to everyone else is the one from 409.

So a one-player room is a real, startable match: the player gets 408, hosts
locally on `127.0.0.1:<its own port>`, and enters the match. A two-player match
is: the host gets 408, reports its port in 409, and the other player gets 301
with that address and port.

## What the server must do, concretely

    on 573:        200, then one 201 per channel, in that order
    on 202:        203 { 0, roomCount, 0 }
                   roomCount x 600
    on 606/610:    607 { result, roomIndex, playerCount, team, option }
    on 400:        relay to the room (captain refused)
    on 403:        if one player -> 404 ALONE; else 408 to the host
    on 409:        remember the port, then 301 to every ready player
    on 301:        the client connects to the address in the packet

## Gaps

1. 601's field meanings. Offsets are known, the mapping is not.
2. What the client sends first on the match connection. Not read yet.
3. Whether the server can tell a match connection from a session connection
   before the client says anything.
4. 569 and 571 are a separate screen switch (569 is server-to-client, screen 10,
   sent only in answer to 571). Not part of this flow.
