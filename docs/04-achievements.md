# Achievements on the revo client

Everything here was read from the shipped client, `SAREVO/game/CShell.dll`,
3,973,120 bytes, md5 `5467eece716992ec2b609c45b88ea035`, image base
`0x10000000`. Section map used for every address: `.text` VMA `0x10001000` at
file offset `0x400`, `.rdata` VMA `0x10259000` at `0x257800`, `.data` VMA
`0x102ab000` at `0x2a9800`.

Two things are marked as not proven at the end. Nothing here has been run
against the real client yet.

## The client already has the list

The client keeps its own achievement table in `.rdata`, 22 entries of 32 bytes
from `0x1026d390` to `0x1026d650` (that address is the loop bound in
`0x100b7ec0`). Each entry is:

| offset | meaning |
| --- | --- |
| +0x00 | achievement id |
| +0x04 | ordinal, the index used to place the value |
| +0x08 | name pointer |
| +0x0c, +0x10, +0x14 | three description pointers |
| +0x18 | level threshold array A, 7 ints |
| +0x1c | level threshold array B, 7 ints |

So the client knows every name and description, and it computes the level
itself: `0x100b8eac` compares the value with the seven thresholds at +0x18 and
counts how many it has passed. It never needs a list, a name, an id or a level
from the server. It needs one current value per achievement.

Example thresholds: Big Head `10, 20, 40, 80, 150, 300, 400` at `0x1026cd1c`;
assault rifle `500, 1000, 3000, 5000, 10000, 15000, 30000` at `0x1026d048`.

## Where a value goes

`0x100b8e44` takes the entry's ordinal and picks the store:

| ordinal | store | setter | packet |
| --- | --- | --- | --- |
| < 0 | local player `+0xc0` | none found | none |
| 0..5 | local player `+0xc4[ord]` | `0x100c6b00` | 661 |
| 6..9 | local player `+0xdc[ord-6]` | `0x100c62c0` | 662 |
| 10..15 | local player `+0xec[ord-10]` | `0x100c64c0` | 663 |
| 16..20 | local player `+0x104[ord-16]` | `0x100c5d20` | 664 |

The four setters clamp a negative value to zero and nothing else, so every
value is an unsigned count.

## The id to slot table

| id | name | ordinal | packet | offset | counted by |
| --- | --- | --- | --- | --- | --- |
| 1 | Big Head | -1 | none | - | not sent, see below |
| 4 | Assault Rifle | 0 | 661 | +4 | kill, weapon category |
| 5 | Sniper Rifle | 1 | 661 | +8 | kill, weapon category |
| 6 | CQ Firearm | 2 | 661 | +0xc | kill, weapon category |
| 7 | Side Arm | 3 | 661 | +0x10 | kill, weapon category |
| 8 | Melee | 4 | 661 | +0x14 | kill, weapon category |
| 9 | Grenades | 5 | 661 | +0x18 | kill, weapon category |
| 11 | Combat Mission | 6 | 662 | +4 | not counted |
| 12 | Intel Mission | 7 | 662 | +8 | not counted |
| 13 | Field Mission | 8 | 662 | +0xc | not counted |
| 14 | Special Mission | 9 | 662 | +0x10 | not counted |
| 16 | Team Deathmatch | 10 | 663 | +4 | win, mode 3 |
| 17 | Demolition | 11 | 663 | +8 | win, mode 5 |
| 18 | Occupation | 12 | 663 | +0xc | not counted |
| 19 | Submission | 13 | 663 | +0x10 | not counted |
| 20 | Capture | 14 | 663 | +0x14 | not counted |
| 21 | Touchdown | 15 | 663 | +0x18 | not counted |
| 23 | Supporting a Comrade | 16 | 664 | +4 | not counted |
| 24 | Clan War Count | 17 | 664 | +8 | not counted |
| 25 | Clan War Victory | 18 | 664 | +0xc | not counted |
| 26 | Playing Together | 19 | 664 | +0x10 | counted: room had 2+ players |
| 27 | Room Leader | 20 | 664 | +0x14 | counted: created the room |

## What moves, and from where

| achievement | source in our server | why |
| --- | --- | --- |
| Team Deathmatch | room option mode 3 at match end, on a win | `IRoom::GetOption().GetMode()` |
| Demolition | room option mode 5 at match end, on a win | same |
| Room Leader | the room's creator | `IRoom::GetSuperPeer()` |
| Playing Together | the room had two or more players at match end | `IRoom::GetPlayerCount()` |

Everything else stays at zero, and each one for a stated reason:

- **The six weapon achievements.** The kill event does carry a weapon, but not
  at the offset our server reads. The client's 302 handler (`0x10158d0f`)
  reads the headshot flag at `+4`, killer at `+8`, victim at `+0xc` and the
  weapon as a word at `+0x1a`, in a 28-byte packet. The 2009 struct we compile
  (`Service/Game.h`, `NN_Kill`) puts its `m_nModelID` right after two ints,
  around `+0x10`. The two disagree, and 302 is not one of the five messages
  whose size the client and the 2009 source share. Counting from our struct
  would credit a random weapon, which is the same class of error as putting a
  value in the wrong slot, so these six are left at zero until the room/match
  work has 302 mapped.
- **The four mission achievements.** The 2009 server never sees a mission
  completion; there is no mission path in it at all.
- **The two clan war achievements.** We do not run clan wars.
- **Occupation, Submission, Capture, Touchdown.** Our room option has only two
  modes, 3 (respawn) and 5 (bomb); it cannot tell these four apart. The revo
  client's own room option has more fields, but our server does not read them.
- **Supporting a Comrade.** Gifts are a client-side packet family (724/726);
  the 2009 server has no gift path.

## The two naming decisions

Occupation is `chamjeon.capture` (점령전) and Capture is `chamjeon.retrieve`
(탈취미션). This is the one place where the evidence is a Korean name in the
2012 seed rather than code. If the two are swapped, the two achievements show
each other's numbers and nothing else breaks.

Big Head (id 1) is the dword at the local player's `+0xc0`. No instruction
anywhere in the image writes that field through a packet; the network code
only zeroes it on reset at `0x10151f80`. It is deliberately left unset, so it
reads zero, which the client draws as not earned.

## The protocol, as we will send it

| packet | direction | bytes | contents |
| --- | --- | --- | --- |
| 653, 655, 657, 659 | client to server | 4 | no payload, a request |
| 661 | server to client | 28 | six ints at +4 |
| 662 | server to client | 20 | four ints at +4 |
| 663 | server to client | 28 | six ints at +4 |
| 664 | server to client | 24 | five ints at +4 |

There is no count field and no id field: the position is the id. The client
checks no length and reads a fixed number of dwords, so the lengths above are
exactly what it consumes.

**The pairing of request to block is not proven.** The client sends four
4-byte requests and reads four blocks, but nothing in the binary ties a
particular request to a particular block. Answering any of the four requests
by sending 661, 662, 663, 664 in that order is therefore deliberate: the
setters write unconditionally and a second full set is idempotent, while a
wrong guess at the pairing would silently fill the wrong array.

The same four blocks are sent once after the player reaches READY, so a client
that lands on the record screen without a fresh transition still has values.

## How it lands in the run

`sql/18_ach_client.sql` is added to the script list in S10 of both
`.github/workflows/client-run.yml` and `.github/workflows/run-server.yml`,
right after `07_weapon_map`, because those steps apply a fixed list rather
than a glob and a new file that is not on it would never run.

## Opening the record screen in the run

The proof is a photograph of the record screen with a number on it, so the run
clicks the button that opens that screen rather than leaving it to a person.

The button is the main screen's record button: rect key `BtnLeftRect`, control
id `0x36`. The main screen's constructor creates it at `0x1008b025` to
`0x1008b04a`:

| address | value | what |
| --- | --- | --- |
| `0x1008b027` | `0x1026838c` | `LBtnRecordC` |
| `0x1008b02c` | `0x10268398` | `LBtnRecordD` |
| `0x1008b031` | `0x102683a4` | `LBtnRecordH` |
| `0x1008b036` | `0x102683b0` | `LBtnRecordN` |
| `0x1008b03b` | `0x102683bc` | `BtnLeftRect`, the rect key |
| `0x1008b040` | `0x36` | the control id |
| `0x1008b04a` | `0x10063bc0` | the button creator |

The creator takes (id, rect key, N, H, D, C, flag): the last key pushed before
the id is the rect, and the four before it are the textures. `BtnLeftRect`
appears in code in one other place, `0x1009a9ed`, where a different screen
builds its own button (id `0xcf`) through a different creator (`0x10063f30`);
on the main screen the key is this button and nothing else. The id is the
record button because the screen switch at `0x100638a1` allocates the screen
and calls `0x100b49a0`, the `CScreenRecord` constructor, at `0x100638be`,
storing screen index 7.

Inside that screen the tab strip is three buttons built by the same
constructor: id `0x7d2` at `0x100b588b` (`LTabRecordC/N/Rt` at `0x1026ea24`,
`0x1026ea30`, `0x1026ea3c`), id `0x7d3` at `0x100b58e7` (`LTabTrophyC/N/Rt` at
`0x1026ea5c`, `0x1026ea68`, `0x1026ea74`) and id `0x7d4` at `0x100b5943`
(`LTabRewardC/N/Rt` at `0x1026ea84`, `0x1026ea90`, `0x1026ea9c`). The strip's
rect key is the section name `ScreenRecord` (`0x1026ea4c`).

Which tab draws the 21 counters is not proven. The constructor does read two of
the four arrays (`0x100c5390` at `0x100b55c4`, `0x100c5070` at `0x100b55ed`), so
the values are on that screen. The run clicks `BtnLeftRect` and captures; if the
tab it opens on shows no numbers, it clicks `LTabTrophyRt` and captures again.

## What is not proven

1. **Nothing has run.** The packet shapes, the lengths and the mapping are
   read from the binary, not observed on the wire. The proof run is the
   seventeen-step client run with `phase=direct`: the record screen showing a
   real value, and that value changing after a match result.
2. **The request-to-block pairing**, as above.
2b. **Which tab of the record screen draws the counters.** The run opens the
   screen itself now (see above) and its constructor reads the arrays, but the
   tab that draws the 21 rows was not traced. The run clicks `LTabTrophyRt` as
   a fallback if the first tab is blank.
3. **The weapon offset in 302**, which is why the six weapon achievements are
   at zero rather than approximated.
