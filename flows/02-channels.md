# Flow 02 - channels and the lobby

Read from the deployed client: `SAREVO/game/CShell.dll`, 3,973,120 bytes, md5
`5467eece716992ec2b609c45b88ea035`, image base `0x10000000`. Section map used for every
address below: `.text` VMA `0x10001000` at file offset `0x400`, `.rdata` VMA `0x10259000` at
file offset `0x257800`.

This file also reads the 2009 sources - `clientsrc2.zip` (`Lib_Packet/Service/Channel.h`) and
`server-src.zip` (`GameServer/Player/State/Login/{Ready,Lobby,Logined}.cpp`, `GameServer.cpp`).
Those are used for names and structure only. Every offset, length and command number below was
read out of the deployed binary; where the two disagree, the binary wins and the disagreement
is called out.

Where the client is silent, the gap is written as a gap and the flow stops there.

## The shape of it

    client -> 573   4 bytes    "open the channel list"          (no payload)
    server -> 200   count byte at +4
    server -> 201   one per channel: index +4, max +6, current +8, name at +0xa
    client -> 202   6 bytes    channel index at +4
    server -> 203   result +4, room count +6, user count +8
    client -> 687   52 bytes   buffer chunk request; the buffer may be the room list (rooms flow)

    client -> 205   4 bytes    refresh        -> server answers 200 + 201 again
    client -> 204   4 bytes    leave channel  -> server answers 200 + 201 again
    client -> 206   6 bytes    quick join, channel index at +4
    server -> 207   result byte at +4
    client -> 574   4 bytes    "close the channel list"          (no payload)

The dispatcher that receives all of this is `0x10155510`. It reads the command word at `+2`
(`0x10155558`) and handles 101..301 through a byte index table at `0x1015a7b8` and a jump table
at `0x1015a784`; anything above 301 goes to `0x10155a83` (302..1002). Every command the client
only ever *sends* - 202, 204, 205, 206, 573, 574 - lands on the default branch at `0x1015a60f`,
which logs `[ERROR] Unknown Packet Command (%d)` (`0x1027b160`). So those six have no receive
handler in the client, which is what makes them safe to define as client-to-server only.

## What the client sends

The client keeps one pre-built buffer per packet inside its network object. The table that sets
them up is at `0x10161570`, and each entry is a single dword `command << 16 | length`:

| buffer | dword | command | length | set at |
| --- | --- | --- | --- | --- |
| `+0x7fe` | `0x00ca0006` | 202 | 6 | `0x10161587` |
| `+0x804` | `0x00cd0004` | 205 | 4 | `0x10161591` |
| `+0x808` | `0x00cc0004` | 204 | 4 | `0x1016159b` |
| `+0x80c` | `0x00ce0006` | 206 | 6 | `0x10161717` |
| `+0xa5c` | `0x023d0004` | 573 | 4 | `0x1016191a` |
| `+0xa64` | `0x023e0004` | 574 | 4 | `0x10161906` |

Each sender fills its own fields, then calls the same send routine `0x10233280` with the socket
object at `this+0x190` and the length taken from the packet's own first word, and only when
`this+0x1234` (connected) is non-zero.

| command | sender | log string | sent when |
| --- | --- | --- | --- |
| 202 | `0x10150620` | `[NETWORK] Send JoinChannel` `0x1027b1a0` | screen state 6 (`0x1015062b`) |
| 205 | `0x10151050` | none | screen state 6 (`0x10151058`) |
| 204 | `0x1014ed30` | none | screen state 1 (`0x1014ed38`) |
| 206 | `0x1014f340` | none | screen state 1 (`0x1014f34b`) |
| 573 | `0x1014fbc0` | `[NETWORK] Send Enter Channel` `0x1027b294` | no state check |
| 574 | `0x1014fdd0` | `[NETWORK] Send Exit Channel` `0x1027b2b4` | no state check |

The state check is `0x10153b80`, which asks the screen manager `0x101055f0`. The numbers are the
client's own; this document does not name them beyond "state 6" (the channel list screen, the
state the 200 handler puts the client into at `0x10155834`) and "state 1" (in a channel).

Callers, for the record: 202 is sent from the channel-list click handler at `0x100659b7`, 205
from `0x100659e6`, 574 from `0x100659fc`, 573 from the screen-enter handler at `0x10065bc4` and
`0x101a6880`, 204 from `0x1008e2bc`, 206 from `0x1008d86d`.

## 573 - CS_EnterChannel, 4 bytes

    +0  2  length   0x0004
    +2  2  command  0x023d (573)

Built by the table at `0x1016191a`, sent at `0x1014fbc0`. No payload. This command does not
exist in the 2009 client or server - it is new in this build, and its only evidence is the
sender, its log string and the buffer table.

The client sends it when the channel-list screen opens, and it waits for nothing in particular:
there is no receive handler for 573 and no state it sets locally. What the client needs next is
200 and the 201s, which is what the server sends in answer (see "What the server must do").

## 200 - SN_Info, the channel count

    +0  2  length
    +2  2  command  0x00c8 (200)
    +4  1  channel count

Handler `0x1015581f` (dispatched from `0x10155510`, case 200). It clears the room-list object
(`0x10066080` at `0x10155827`), sets screen state 6 (`0x10114a80` at `0x10155834`), then reads
the count byte at `+4` (`0x10155839`) and clamps it before storing it (`0x10066040` at
`0x10155889`):

- client in its normal mode: the count is capped at 2 (`0x1015587b`-`0x10155889`);
- client in its WAR mode (`0x100c5840`, which is `[obj+0x2dbc] == 1`): the count becomes
  `count - 2`, or 0 when the count is below 2 (`0x10155855`-`0x10155870`).

There is no state check on 200, so it is accepted at any time. That matters: 200 is what puts
the client into state 6, and 201 requires state 6.

## 201 - SN_Enter, one channel

    +0   2  length
    +2   2  command  0x00c9 (201)
    +4   1  channel index
    +6   2  max users
    +8   2  current users
    +0xa     channel name, NUL-terminated

Handler `0x10155894`. It requires state 6 (`0x10155899`) and drops the packet otherwise. It reads
the index at `+4` (`0x101558a2`) and then applies the mode rule: in normal mode an index of 2 or
more is dropped (`0x101558cd`-`0x101558d4`); in WAR mode an index below 2 is dropped
(`0x101558be`-`0x101558c5`). So the deployed client will only ever display:

- normal mode: channels 0 and 1;
- WAR mode: channels 2 and 3.

The name at `+0xa` (`0x101558da`) is copied with `sprintf_s` into a 64-byte buffer (`0x100109d0`,
format `"%s"` at `0x1025d6b0`, size `0x40` at `0x101558ec`), so the display truncates at 63
characters. An empty name is not an error: the client then formats `"%s-%d"` (`0x10266e58`) from
a type string at `0x100c5030` and `index + 1` (`0x101558f9`-`0x10155906`). In WAR mode the two
names are replaced outright with `Egypt Server WAR` (`0x1027bbd0`) and `Japan Server WAR`
(`0x1027bbe4`) at `0x10155933`-`0x10155953`.

Finally the entry is added with `0x10065200(index, name, max at +6, current at +8)`
(`0x1015595f`-`0x10155978`).

The 2009 `SN_Enter` has no name field. The deployed client reads one, so the 2009 struct does not
survive as-is.

## 202 - CQ_Join, 6 bytes

    +0  2  length   0x0006
    +2  2  command  0x00ca (202)
    +4  1  channel index
    +5  1  padding, never written

Sender `0x10150620`. The index comes in as an argument and is stored at `+4` (`0x10150661`); the
buffer is otherwise untouched. The send only happens in state 6 (`0x1015062b`). This is the only
channel command whose argument the client itself chooses, and it comes from the selected row of
the channel list (`0x100659ae`).

## 203 - SA_Join

    +0  2  length
    +2  2  command  0x00cb (203)
    +4  1  result        0 success, 1 wrong index, 2 full
    +6  2  room count
    +8  2  user count

Handler `0x1015e820`, dispatched from `0x10155a6d`. It logs `[NETWORK] Recv JoinChannel: %d`
(`0x1027bbf8` at `0x1015e844`) and switches on the result byte at `+4` (`0x1015e83d`):

- 1: posts UI message `0xb7` (`0x1015e8bb`);
- 2: posts UI message `0xb8` (`0x1015e883`);
- 0: sets `this+0x12b8 = 1` (`0x1015e94e`), stores the room count from `+6` into `this+0x1298`
  (`0x1015e958`) and the user count from `+8` into `this+0x1294` (`0x1015e962`), then builds and
  sends **687** (below).

So the room and user counts are only read on success, and they are both `short`.

## 687 - sent after 203; a chunk of a buffer transfer (rooms flow)

Sent from the 203 success path at `0x1015e8f9`-`0x1015e92f`, built in a 52-byte stack buffer:

    +0   2  length   0x0034 (52)
    +2   2  command  0x02af (687)
    +4   4  zero
    +8   1  6
    +9      41-byte string field, filled with "" (strcpy_s, size 0x29 at 0x1015e900)

687 has no counterpart in the 2009 client source, and this flow does not establish what this send
means or what answers it. It is recorded here only because joining a channel is what sends it.

This command was described as the room-list request until the rooms flow read the receive path.
That was wrong and has been corrected: received, 687 is a 244-byte chunk of a buffer transfer,
paired with 685 which opens the buffer by id. flows/03-rooms.md carries the addresses and the
length checks. Whether the room list travels this way is not established there either.

## 204 - CN_Away, 4 bytes

    +0  2  length   0x0004
    +2  2  command  0x00cc (204)

Sender `0x1014ed30`, sent in state 1. No payload. On the client side, the caller at `0x1008e2bc`
clears the room list right after sending (`0x10066080` at `0x1008e2c9`), so the client expects the
server to send the channel list again in answer. That matches the 2009 server, which answers
`CN_Away` with `SN_Info` plus one `SN_Enter` per channel.

## 205 - CN_Refresh, 4 bytes

    +0  2  length   0x0004
    +2  2  command  0x00cd (205)

Sender `0x10151050`, sent in state 6. No payload. The 2009 server answers it with the same
`SN_Info` + `SN_Enter` list; nothing in the deployed client contradicts that.

## 206 - CQ_QuickJoin, 6 bytes

    +0  2  length   0x0006
    +2  2  command  0x00ce (206)
    +4  1  channel index
    +5  1  padding

Sender `0x1014f340`, sent in state 1. The index argument is stored at `+4` (`0x1014f369`); a
second dword argument is kept client-side at `this+0x12c0` (`0x1014f360`) and is not sent. The
caller at `0x1008d86d` passes the index.

## 207 - SA_QuickJoin

    +0  2  length
    +2  2  command  0x00cf (207)
    +4  1  result        0 success, 1 wrong channel, 2 channel full

Handler `0x10155982`, log `[NETWORK] Recv ChannelQuickJoin` (`0x1027bc3c` at `0x10155987`). It
reads **only** the result byte at `+4` (`0x10155992`) and switches:

- 0: `GetTickCount` (`0x102591e4`) into `0x103072f8`, then `0x1008ca20` (`0x101559e7`);
- 1: sets `this+0x12c0 = -1` and calls `0x100fe720(1)` (`0x101559cb`);
- 2: sets `this+0x12c0 = -1` and posts UI message `0xb8` (`0x101559a8`).

The 2009 `SA_QuickJoin` also carries a channel index and room/user counts. The deployed client
never reads them, so they can be dropped, or kept for symmetry - the client will not look.

## 574 - CS_ExitChannel, 4 bytes

    +0  2  length   0x0004
    +2  2  command  0x023e (574)

Built by the table at `0x10161906`, sent at `0x1014fdd0`. No payload, no state check, no receive
handler. Like 573 it does not exist in the 2009 sources.

## What the server must do

1. Two channels. Index 0 and 1, because that is all a normal-mode client will display, and
   indices 2 and 3 only exist for a WAR-mode client. The channel count is configuration, not
   data: the 2009 server reads `ChannelCount` and `ChannelMaxUser00`/`ChannelMaxUser01` from its
   console table (`GameServer.cpp:100`-`121`) and builds the channels from that. There is no
   database table for channels in `schema.sql`.
2. On 573: send 200 with the count, then one 201 per channel, in index order. This is also the
   correct answer to 205 and to 204. The order is not optional: 200 sets the client's state 6
   (`0x10155834`) and 201 is dropped outside state 6 (`0x10155899`).
3. On 202: if the index is not a channel we run, answer 203 result 1. If the channel is at
   capacity, answer 203 result 2. Otherwise put the player in the channel's lobby and answer
   203 result 0 with the channel's room count at `+6` and its lobby user count at `+8`.
4. On 204: take the player out of the channel, back to the channel-list state, and send 200 plus
   201s.
5. On 205: send 200 plus 201s.
6. On 206: pick a joinable room in the named channel and answer 207 with result 0, or 1 if the
   channel does not exist, or 2 if it is full. Nothing else in 207 is read.
7. On 574: nothing is required by any address in the client. Our server treats it as a no-op.

Because 200 is accepted at any time and 201 needs the state 200 sets, the server may also send
200 + 201s immediately after the 101 login success, as the 2009 server does in
`Logined::castChannel` (`Logined.cpp:178`). Both paths work; sending on 573 as well is harmless
and is what the client's own screen flow suggests.

## Database

Nothing. No table, no procedure. Channels are server configuration and the lobby is memory. The
only database work in this flow's path is the login row read in flow 01.

## What of the 2009 server survives

| 2009 code | verdict | reason |
| --- | --- | --- |
| `Ready::OnPacket` (202, 205) | survives as the state machine | the two commands and their answers are unchanged |
| `Ready::joinable` | survives as written | wrong index / full / success matches the deployed result byte exactly |
| `Ready::castJoinSuccess` | survives | sends the room and user counts the client reads at `+6`/`+8` |
| `Ready::onRefresh`, `Lobby::onAwayChannel` list push | survives, merged | both are the same 200 + 201s answer; make it one function |
| `Lobby::onQuickChannel` | survives in shape | 207 result byte only; the extra fields are ignored |
| `Channel::SN_Enter` (2009) | dropped | no name field; the deployed client reads one at `+0xa` |
| `Channel::SA_QuickJoin` (2009) | trimmed | the client reads the result byte only |
| - | new | 573 and 574 have no 2009 counterpart and need handlers |

## Gaps

1. **573 and 574 do not exist in the 2009 sources.** Their senders and their absence from the
   receive dispatcher are established; what the original server answered to 573 is not. Our
   server answering with 200 + 201s is an inference from the client's state machine, and is
   marked as such.
2. **The length of 201 is not fixed by the client.** It reads a NUL-terminated name at `+0xa`
   and truncates the display at 63 characters, and it checks no length. Our definition uses a
   32-byte name field. That 32 is our choice, not the client's.
3. **The channel count must match what the client will display.** The client's mode flag
   (`0x100c5840`, `[obj+0x2dbc] == 1`) decides whether it accepts indices below 2 or 2 and up.
   Where that flag is set from is not established here. A server that runs two normal channels
   against a client in WAR mode gets both entries silently dropped (`0x101558d4`), and the
   reverse is also true.
4. **687 is observed, not understood.** Its layout is above; what this 52-byte send means is not
   established. Received it is a buffer chunk, not the room-list request - see flows/03-rooms.md.
5. **The empty-name fallback** formats `"%s-%d"` with a string from `0x100c5030`. That getter is
   not named here; it only matters if we send empty channel names.
