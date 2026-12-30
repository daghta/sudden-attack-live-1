# Flow 03 - rooms: the list, create, join, and change option

Read from the deployed client: `SAREVO/game/CShell.dll`, 3,973,120 bytes, md5
`5467eece716992ec2b609c45b88ea035`, image base `0x10000000`. Section map used for every
address below: `.text` VMA `0x10001000` at file offset `0x400`, `.rdata` VMA `0x10259000` at
file offset `0x257800`.

This file also reads the 2009 sources - `clientsrc2.zip` and `server-src.zip`
(`Share/Packet/Service/Room.h`, `Share/LogicObject/Room/{Option.h,Option.cpp,Type.h}`,
`GameServer/Player/State/Login/Lobby.cpp`). Those are used for names and structure only. Every
offset, length and command number below was read out of the deployed binary.

The receive dispatcher is `0x10155510`: commands 302..1002 go through the byte table at
`0x1015ab10` and the jump table at `0x1015a848` (`0x10155a83`). Every room command below was
resolved through it, one command at a time, and the handler address given is the table's target.

## The numbering matches the 2009 source

`Room.h` in 2009 numbers from `s_nRoomCode`; the deployed build uses the same base, 600, and
four handlers confirm it independently:

| command | 2009 name | deployed evidence |
| --- | --- | --- |
| 600 | (2009 `SN_Enter`, repurposed) | `[DEBUG] SC_RoomList - GameModeIndex: %d` `0x1027bc78`, handler `0x1015730a` |
| 606 | `CQ_Join` | client-only; send buffer `0x858`, 24 bytes, `0x101615af` |
| 607 | `SA_Join` | `[NETWORK] Recv JoinRoom : %d` `0x1027bccc`, handler `0x1015eab0` |
| 610 | `CQ_Create` | send buffer `0x812`, 70 bytes, `0x101615a5` |
| 611 | `SA_Create` | `[NETWORK] Recv CreateRoom : %d` `0x1027bcac`, handler `0x10157851` |
| 614 | `NN_ChangeOption` | send buffer `0x8a8`, 36 bytes, `0x10161609`; handler `0x101575b0` |
| 615 | `SN_ChangeOption` | handler `0x101575bd` |
| 616 | `SN_ChangeOptionFail` | handler `0x101575ca` |

The send buffers come from the packet table at `0x10161570`, where each entry is one dword
`command << 16 | length`.

## The room option is an 11-byte bitfield

Every room packet carries the same option blob. In this build it is 11 bytes, and the client
reads and writes it through a family of one-line accessors on the blob itself. This is the most
important thing in this flow: the 2009 `Option` is 6 bytes, this one is 11, so any code that
copies or serialises the 2009 struct is wrong here.

| offset | mask / formula | reader | writer | 2009 field |
| --- | --- | --- | --- | --- |
| +0 | `& 0x01` | `0x10007540` | - | `m_cOption` BALANCE |
| +0 | `>>1 & 0x01` | `0x10007480` | - | `m_cOption` RUNBATTLE |
| +0 | `>>2 & 0x01` | `0x10007520` | - | `m_cOption` PASSWORD |
| +0 | `>>3 & 0x01` | `0x10007530` | - | `m_cOption` PLAYING |
| +1 | `& 0x0f` | `0x100074d0` | - | `m_cModeTeam` low nibble, mode (3 or 5) |
| +1 | `>>4` then `+1` | `0x100074f0` | - | `m_cModeTeam` high nibble, team max 1..8 |
| +2 | `& 0x0f` -> table `0x10259ba8` | `0x10007500` | - | `m_cTimeKill` low nibble, time |
| +2 | `>>4` then `+1`, `*20` | `0x100074b0` | - | `m_cTimeKill` high nibble, kill limit 20..160 |
| +3 | clamped to 1..15 | `0x100074e0` | - | `m_byRound` |
| +4 | byte | `0x100074c0` | - | `m_byMap` |
| +5 | byte | `0x100074a0` | `0x10007570` | none in 2009; logged as `GameModeIndex` |
| +6 | byte | `0x10007510` | `0x10007560` | none in 2009 |
| +7 | dword | `0x10007490` | `0x10007550` | none in 2009 |

The 2009 packing in `Option.cpp` agrees byte for byte on +0 through +4: `m_cOption` bits
`0x01/0x02/0x04/0x08`, `m_cModeTeam` low nibble mode and high nibble team, `m_cTimeKill` low
nibble time and high nibble kill, then round and map. Bytes 5, 6 and the dword at 7 do not
exist in 2009 and their meaning is not established here - only their offsets and the fact that
the client reads and writes them.

Note that the create sender writes the mode into +5 (`0x10007570`, `0x1014f975`) as well as
packing it into +1, so a server that only fills +1 would leave +5 at zero.

## 610 - CQ_Create, 70 bytes

    +0     2  length   0x0046
    +2     2  command  0x0262 (610)
    +4    17  password, NUL-terminated (copied at 0x1014f8c0, lands at +4)
    +0x15 37  room name, NUL-terminated (strcpy_s size 0x24 at 0x1014f8f1, buffer +0x15)
    +0x3a 11  option
    +0x45  1  padding

Sender `0x1014f7e0`. It takes 0x24 bytes of arguments and only sends in screen state 1, or in
state 10 when the mode argument is 5 (BOMB) (`0x1014f804`-`0x1014f824`). The buffer and its
length come from the table entry at `0x101615a5`; the send is at `0x1014f9de`.

The field order is the 2009 `CQ_Create` exactly: `m_strPass[17]`, `m_strName[37]`,
`m_stOption`. `Room::Type` in 2009 gives `s_nName = 37` and `s_nPass = 17`, and 4 + 17 + 37 + 11
= 69, padded to 70.

## 611 - SA_Create

    +0  2  length
    +2  2  command  0x0263 (611)
    +4  1  result, 0 = success
    +5  1  team
    +8  4  room index, read as a dword (0x101578be)

Handler `0x10157851`. Logs `[NETWORK] Recv CreateRoom : %d` (`0x1027bcac`). It accepts the
packet in state 1 or state 10 (`0x1015786c`-`0x1015787f`); a non-zero result posts UI message 6
and stops (`0x101578b2`). On success it stores the index at `+8` (`0x101578be`), the team at
`+5` (`0x101578db`) and switches the client to state 3 (`0x101578f4`).

The 2009 `SA_Create` is only `{result, team}`. This build reads a room index as well.

## 606 - CQ_Join, 24 bytes

    +0  2  length   0x0018
    +2  2  command  0x025e (606)
    +4  2  room index
    +6 18  password, NUL-terminated

Sender `0x10150690`, sent only in state 1 (`0x1015069b`). The index argument is stored at `+4`
(`0x101506e4`) and the password is copied to `+6` (`0x101506b0`-`0x101506d1`). Matches the 2009
`CQ_Join` (`m_nRoomIndex`, `m_strPass[s_nPass + 1]` = 18) and its 24-byte length.

## 607 - SA_Join

    +0   2  length
    +2   2  command  0x025f (607)
    +4   1  result        0..7 are all dispatched (jump table 0x1015ed04)
    +6   2  room index
    +8   1  user count
    +9   1  team
    +0xa 11  option

Handler `0x1015eab0`. Logs `[NETWORK] Recv JoinRoom : %d` (`0x1027bccc`), requires state 1
(`0x1015ead6`), switches on the result byte at `+4` (`0x1015eae8`). The success path reads the
user count at `+8` (`0x1015eafe`, logged as `UserCnt: %d`, `0x1027bcec`), the room index at `+6`
(`0x1015eb0e`), the team at `+9` (`0x1015eb30`), sets state 3 (`0x1015eb49`) and reads the option
blob at `+0xa` (`0x1015eb50`, `0x1015eb5b`).

This is the 2009 `SA_Join` field order exactly: result, room index, player count, team, option.

## 614 - NN_ChangeOption, 36 bytes

    +0     2  length   0x0024
    +2     2  command  0x0266 (614)
    +4     4  room index, read as a dword
    +8    11  option
    +0x13 17  sent, not read by any handler found here

Handler `0x101575b0` calls `0x1015d3e0(packet, 0)`. That function, on the relayed path, requires
state 3 (`0x1015d485`) and reads the option blob at `+8` and the room index dword at `+4`
(`0x1015d477`).

The buffer is 36 bytes (`0x10161609`). 4 + 4 + 11 = 19, so the last 17 bytes are sent and
nothing in the client reads them. The 2009 `NN_ChangeOption` has no such field, but 17 is
`s_nPass`, so a password may be intended there. **That is a gap, not a definition.**

## 615 - SN_ChangeOption

Same shape as 614: handler `0x101575bd` calls `0x1015d3e0(packet, 1)`, which requires state 1
(`0x1015d3f3`) and reads the room index at `+4` and the option blob at `+8`.

## 616 - SN_ChangeOptionFail

    +0  2  length
    +2  2  command  0x0268 (616)
    +4  1  result      2009: 1 FAIL_TEAMMAX, 2 FAIL_MODE

Handler `0x101575ca`. Requires state 3, and when the client's mode field at `[obj+0x3010]` is 5
it shows `Could not save the bot room settings.` (`0x1027b138`, `0x101575f8`).

## 600 - a room entry, and 687/685 - the buffer that carries them

**600** is one room, handler `0x1015730a`:

    +0     2  length
    +2     2  command  0x0258 (600)
    +4     2  room index
    +6     1  byte, read at 0x101573b8
    +7    11  option
    +0x12  1  byte, read at 0x1015739f
    +0x13  1  length of the string that follows
    +0x14     that many bytes

It logs the option's `GameModeIndex` (`0x100074a0` on the blob at `+7`), requires state 1,
computes the string end as `+0x14 + byte[+0x13]` (`0x10157342`-`0x1015734c`) and hands the room
index, the string and the option fields to `0x1008a8b0`, which inserts the room into the list.

Which of `+6`, `+0x12` and the string at `+0x14` is the room name and which the host nick is not
established, and the argument order into `0x1008a8b0` has not been decoded.

**687 is not the room-list request.** The client sends 687 after a successful 203 (52 bytes:
dword 0 at +4, byte 6 at +8, a 41-byte string at +9), but the same command's receive path is a
244-byte chunk of a buffer. Handler `0x10159037` calls `0x1015f6c0`, which branches on the
command word:

- 685 (`0x2ad`), length must be `0x10` (`0x1015f6eb`): id at `+4`, a code at `+0xc`, and a value
  at `+8` compared against `0x102ad524` (`0x1015f767`). Code 2 with a non-zero id stores that id
  as the current buffer id (`0x1015f78d`-`0x1015f7a0`). Code 4 shows the text at `0x1027ae20`,
  code 3 or 5 the text at `0x1027ae60` (`0x1015f7b7`-`0x1015f7f2`).
- 687 (`0x2af`), length must be `0xf4` = 244 (`0x1015f810`): `+4` must equal the stored buffer id
  (`0x1015f82c`), `+8` is the total size (sanity-checked against `0x1fffc` at `0x1015f838`),
  `+0xc` the offset, `+0x10` the chunk length, capped at `0xe0` = 224 (`0x1015f85c`-`0x1015f866`),
  and then the payload is copied. A mismatch shows the text at `0x1027aea4` (`0x1015f878`).

So the picture is a chunked buffer transfer: the client asks with a 52-byte 687 (a type byte 6
and a name string, empty in the one send observed), the server opens it with a 685, sends 687
chunks of up to 224 payload bytes, and the client assembles them. That reading is an inference
from the checks above, not a decoded state machine.

**Where the room list actually arrives is not settled.** `0x10158160` (command 400) logs
`[NETWORK] Recv ReturnBufferRoom  UserCnt: %d` (`0x1027bd1c`), which is the obvious candidate: a
buffer of rooms with a user count. It has not been decoded.

## What the server must do

1. Get the room list to the client: one 600 per room, in the channel the player is in, carried
   either as 600 entries or through the 685/687 buffer transfer. Which one it is, and what 600's
   `+6`, `+0x12` and string fields mean, is the open item of this flow.
2. On 610: create the room with the given name, password and option, then answer 611 with result
   0, the team and the new room index. The 2009 server validates the mode and rejects anything
   that is not RESPAWN (3) or BOMB (5) (`Lobby.cpp:242`-`255`), which is exactly the pair the
   deployed client can send.
3. On 606: join by index and password. Answer 607 with the result, the room index, the user
   count, the team and the room's option. All eight result values are dispatched by the client,
   so any non-zero value reaches some handler; only 0 is a success path.
4. On 614: apply the option and relay 615 to everyone in the room, or answer 616 with a result
   when the option is refused. The option is 11 bytes here, not 6 - every copy must be sized
   from this build.
5. Keep the option's mode in both places the client reads it: the low nibble of +1 and the whole
   byte at +5.

## Database

Nothing in this flow touches the database in the 2009 server. Rooms are memory objects created
through `IRoom::IFACTORY()->Create(...)` (`Lobby.cpp:262`) and destroyed when empty. Room names
and options are not persisted.

## What of the 2009 server survives

| 2009 code | verdict | reason |
| --- | --- | --- |
| `Room.h` packet structs 600..616 | survives as names and order | the deployed field order matches on 606, 607 and 610 field for field |
| `Option` (`Option.h`/`Option.cpp`) | rewritten | 6 bytes in 2009, 11 in this build; the packing of the first 5 bytes is identical |
| `Lobby::onCreateRoom` | survives in shape | mode validation, factory create, answer with result/index/team |
| `Lobby::onJoinRoom` | survives in shape | result codes and the option echo are the same |
| `Lobby::onQuickJoinRoom` | survives | room-level quick join is 608, unchanged |
| `Room::Provider` | survives | index allocation and lookup are not wire-facing |
| `SA_Create` (2009, 2 bytes) | extended | this build reads a room index at `+8` |

## Gaps

1. **600's field set is not established.** The offsets above are read by the handler; their
   meanings and the argument order into `0x1008a8b0` are not decoded. The room list is the one
   part of this flow that cannot be written yet.
2. **687/685 is a chunked buffer transfer, read but not decoded.** The length checks, the id
   match and the 224-byte chunk cap are established; the state machine around them, and whether
   the room list travels this way, are not. Command 400 (`ReturnBufferRoom`, handler `0x10158160`)
   is the other candidate for the list and has not been decoded either.
3. **614's last 17 bytes** are sent and never read. A password is the obvious guess and is not
   evidence.
4. **Option bytes +5, +6 and the dword at +7** exist only in this build. Their meaning is not
   established; only their offsets, their readers and their writers are.
5. **611's room index** is pushed as a dword (`0x101578be`) while 607's is a word (`0x1015eb0e`).
   Whether the field is 2 or 4 bytes on the wire cannot be told from the client, because it
   reads a dword either way. Sending 4 zero-extended bytes satisfies both.
6. The 2009 `Room/Process/*` state machine has not been read yet; this flow covers the packets
   and the option, not the room's internal states.
