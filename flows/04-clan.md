# The clan flow, from the deployed client

Read from `SAREVO/game/CShell.dll`, 3,973,120 bytes,
md5 `5467eece716992ec2b609c45b88ea035`, built 2026-12-17, image base
`0x10000000`. Every address below is a virtual address in that image.

The structs are in `source/Server/Share/Packet/Service/Clan.h`, one comment per
field with the address that reads or writes it. The tables are in
`sql/18_clan.sql`.

## The clan family is not 544-599

The earlier reading said the clan family was the 544-599 block. It is not. That
block is a mix: 544 is sent only from screen 3, 568 is training mode, 573 and
574 are channel enter and exit, and 548, 551, 553, 557, 561, 564, 566, 576,
578, 581, 582, 590, 592 and 599 are room and match packets.

The clan commands are the ones below, found two ways:

- **Client to server**: the packet table (`packets/client-packet-table.csv`)
  gives command, length and the member offset in the network object; the
  function that builds each one was found from the member offset and read.
- **Server to client**: the receive dispatcher at `0x10155510` switches on the
  command word. Above 301 it does `sub eax, 0x12e; cmp eax, 0x2bc; ja default`
  and then indexes a byte table at `0x1015ab10` into a pointer table at
  `0x1015a848`; each case body ends with `jmp 0x1015a623`. The handlers below
  were read out of that table and disassembled.

## Client to server

| cmd | bytes | built by | what it carries |
| --- | --- | --- | --- |
| 519 | 26 | `0x1014f760` | create clan; name at +4, NUL at +0x18, at most 21 characters |
| 526 | 108 | `0x1014f490`, filler `0x101613d0` | invite; inviter nick at +4, invitee nick at +0x2d, clan name at +0x56 |
| 539 | 4 | `0x1014fc00` | enter clan page, no payload |
| 542 | 4 | `0x1014fe10`, `0x10150540` | close clan page from screen 7, no payload |
| 546 | 88 | `0x10152290` | accept invite; clan name at +5, at most 21 characters |
| 547 | 46 | `0x1014f5e0` | leave clan; clan name at +4, at most 21 characters |
| 571 | 4 | `0x1014ffd0` | close clan page from screen 10, no payload |
| 584 | 26 | `0x10151290` | search clan; name at +4, and the client writes its own length as 6+strlen |
| 594 | 8 | `0x101514b0` | clan effect id at +4 |
| 644 | 46 | `0x1014f560` | kick; target nick at +4, at most 41 characters, NUL at +0x2c |
| 647 | 4 | `0x1014f680` | member list request, no payload |
| 648 | 20 | `0x1014f010` | clan mark; four dwords at +4, +8, +0xc, +0x10 |
| 672 | 26 | `0x1014f090` | change clan name; name at +4, length word 6+strlen |

Each of these is logged by the client with its own string, which is how the
builder was tied to the command: `[NETWORK] Entering Clan Page`,
`[NETWORK] Requesting clan member list`, `[NETWORK] Send Exit Clan`,
`[NETWORK] Send CS_SearchClan -> '%s'`, `[NETWORK] Sending Clan Invite: ...`,
`[NETWORK] Sending Clan Invite Accept for clan: %s`,
`[NETWORK] Sending Clan Leave for clan: %s`, `[NETWORK] Sending Clan Kick for:
%s`, `[NETWORK] CS_ChangeClanMark - ...`, `[NETWORK] CS_ChangeClanName -
Clan(%s)`, `[NETWORK] Send SetClanEffect: %d`.

## Server to client

| cmd | bytes | handler | what the client reads |
| --- | --- | --- | --- |
| 520 | 109 | `0x1015a20e` | create result: byte at +4, clan name at +0x44 |
| 539 | 4 | `0x10156f83` | nothing; the handler is only `GotoScreen(7)` |
| 540 | 324 | `0x10156e2f` | clan info: name +4, owner +0x2d, message +0x56, members +0x120, win +0x124, lose +0x128, owner grade +0x12c, emblem back +0x130, emblem +0x138, back id +0x13c, emblem id +0x140 |
| 541 | 68 | `0x1015f4d0` | member row: nick +4, dwords at +0x30/+0x34/+0x38/+0x3c, byte at +0x40 |
| 542 | 4 | `0x10156ceb` | if on screen 7, `GotoScreen(1)` |
| 545 | 88 | `0x101563af` | invite notice: the client first checks the length word is 88, then result at +4, clan name at +5, inviter at +0x2e |
| 552 | 45 | `0x10156766` | "%s has joined the clan" from the nick at +4 |
| 571 | 4 | `0x10156d0b` | if on screen 10, `GotoScreen(1)` |
| 585 | 86 | `0x10156823` | search result: byte at +4 (0 found, 1 not found, else error); on 0 the clan name at +0x2c, dwords at +8/+0xc/+0x10, master nick at +0x41, dwords at +0x14/+0x18/+0x1c/+0x20/+0x24/+0x28 |
| 645 | 53 | `0x101566d0` | kick result: byte at +5 = 1 means the reader was kicked ("You have been kicked out of the clan."); otherwise the byte at +4 picks the kicker's message (0 ok, 1 not in a clan, 2 member not found, 3 not in your clan, 4 no permission, 5 cannot kick yourself, 6+ failed) and the nick is at +0xc |
| 649 | 24 | `0x10157dc1` | clan mark result: byte at +4, four numbers at +8/+0xc/+0x10/+0x14 (back, back id, emblem, emblem id) |
| 673 | 46 | `0x10157dd7` | clan name result: byte at +4, new name at +5; only result 0 is implemented |
| 674 | 64 | `0x10157dcc` | clan name broadcast: old and new name, logged as "ClanNameChanged %s -> %s" |
| 595 | 12 | `0x10155aa1` | clan effect result: byte at +4, effect id at +8 |
| 646 | 8 | `0x10157550` | leave result: byte at +4 (0 left, 1 not in a clan, else failed), disbanded flag at +5 |

Read but not implemented: 554 (clan mark result, `0x10157c1f`) and 583 (search
result row, `0x101579c5`), neither of which the server sends. 674 (the name
change broadcast) is not sent either: the client that changed its name updates
itself from 673, and 674's layout is a 64-byte read this pass has not confirmed
against a real one.

## The sequence

**Opening the page.** The Clan button on the client's screen 1 (CScreenMain, the
room list) is the only way in: its click case is at `0x1008dc0a` in the screen's
click dispatcher (`0x1008d887`), it calls `0x1014fc00`, and that sends 539. The
server answers with 539 and nothing else, and the client's receive handler
switches to screen 7. There is no second entry: 569, which switches to screen
10, is never sent by the client at all and is not in its packet table.

**Filling the page.** On opening, the page asks for its content with 647. The
server answers 540 (the clan: name, owner, message, member count, record,
emblems) and then one 541 per member, owner first.

**Creating.** The page's create button opens the popup at `0x1001e200`, which
asks "Creating a clan will cost 10,000 points. Do you want to proceed?"
(`0x1025c030`); the confirm callback `0x1001df70` sends 519 with the typed name.
The server answers 520: result 0 shows "Congratulations! Clan '%s' has been
created successfully!" and the name has to be at +0x44. Any result other than 0
or 2 makes the client do nothing at all, so a refusal is silent on this client.

**Leaving.** The page's leave button sends 547 with the clan name. The server
answers 646, whose result 0 makes the client show either "You were the last
member, so the clan has been disbanded." or "You have left the clan." and then
returns to the room list. Closing the page itself is 542, answered with 542,
which returns the client from screen 7 to screen 1.

**Joining** is by invitation, not by application: a member sends 526 with the
inviter's nick, the invitee's nick and the clan name; the server sends 545 to
the invitee, whose client opens the invitation dialog; accepting sends 546 with
the clan name, and the server answers 552 to everyone in the clan and 540 plus
541 to the new member.

## What the server does with it

`Lobby::OnPacket` handles 519, 526, 539, 542, 546, 547, 571, 584, 594, 644, 647, 648 and 672. A
player is in that state while the channel screen is up, which is the screen the
Clan button lives on, so every clan request arrives there. The store is
`source/Server/GameServer/Clan.h`, in memory for this build.

## What works and what does not

Works: the page opens (539 in, 539 out), fills with a clan and its members (647
answered with 540 and 541), create (519 answered with 520 and then the page
refilled), leave (547 answered with 646, and 542 closes the page), invite and
accept (526, 545, 546, 552), the effect acknowledgement (594 answered with
595), kick (644 answered with 645, and the kicked player gets 645 with the +5
flag), clan mark (648 answered with 649), clan name change (672 answered with
673 and a refill) and search (584 answered with 585).

Does not: nothing is saved. The store is memory, so a clan disappears when the
server restarts. `sql/18_clan.sql` has the tables and procedures, and the server
does not call them yet.

Refusals are silent for mark (648) and name change (672): their failure codes
are switches this pass did not pin down, so a refusal sends nothing rather than
a code that might print the wrong reason. Search (584) and kick (644) do answer
with a reason, because their tables are known.

Kick only removes the row and drops the target from the store's index. It does
not tell the kicked player's client to close the clan page beyond that one
packet, and it does not touch the clan chat beyond the nick the client reads.
