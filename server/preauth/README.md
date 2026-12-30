# preauth - the interface note

The launcher-to-game-server handoff and the login handshake the revo client
expects, as a self-contained module: `preauth.h`, `preauth.cpp`, one self-test.

It opens no sockets, owns no database handle and knows nothing about the rest of
the server. The game server keeps its own I/O and its own SQL, and calls in at
three points.

Everything here was read out of the deployed `CShell.dll`
(`5467eece716992ec2b609c45b88ea035`); the addresses are in
[`../../docs/02-launcher-and-handoff.md`](../../docs/02-launcher-and-handoff.md).

---

## 1. On accept, before any game byte

The launcher connects to the game port and sends one line before anything else:

```
RVPA 1 <64 lowercase hex characters>\n
```

So the first thing to do on a new connection is read into a small buffer and
decide what the connection is:

```cpp
char buf[128];
int n = recv(s, buf, sizeof buf, 0);           // at least 5 bytes
sarevo::PreAuthFrame f = sarevo::ParsePreAuth(buf, n);

if (!f.is_preauth) {
    // a bare client: no launcher. Answer the handshake, refuse at 101.
} else if (!f.valid) {
    // malformed frame: answer "ERR <f.error>" and treat the connection as unauthenticated
} else {
    // f.token_hex: 64 hex characters. Consume it, then answer.
}
```

`ParsePreAuth` looks for the newline inside the first 128 bytes. If it returns
`is_preauth && !valid && error == "unterminated"`, more bytes are needed: read
again before deciding.

**Whatever happens next, the identity of that connection is fixed here.** Nothing
later in the stream may change it.

## 2. Consuming the ticket

```cpp
sarevo::ConsumeTicketSql();
// "EXEC dbo.SA_ConsumeLaunchTicket @i_token_hash = @hash, @i_ip = @ip"
```

Run it with the SHA-256 of the token - 32 raw bytes, not the hex text - and the
connection's address. It answers with one row:

| `rtn` | meaning | what to do |
| --- | --- | --- |
| `0` | consumed | bind the connection to `user_no` |
| `-1` | unknown or expired | refuse |
| `-2` | already used | refuse |

Then answer the launcher, one line:

```cpp
send(s, "OK <user_no>\n");     // or
send(s, "ERR expired\n");
```

The launcher logs that line verbatim, which is why the reason is a word and not a
number.

`-1` and `-2` are the same answer to the player. The difference exists for the
server's log: `-2` on a quiet server is somebody replaying a ticket.

## 3. The handshake

After the preauth line (or without it, for a bare client) the connection carries
normal game packets: `{u16 length, u16 command}` and a body.

| in | out | call |
| --- | --- | --- |
| `111`, length 4 | `112`, 36 bytes, command `0x70`, 32 random bytes at `+4` | `Build112(nonce)` - keep the nonce against the connection |
| `113`, length 388 | `101` | authenticated: `Build101Ok(user_no)`. Not authenticated: `Build101Refused(text)` |
| `687`, length 52 | none | the channel flow - not this module |

The 384 bytes of `113` are read for their length and dropped. They are encrypted
to a 3072-bit key we do not have, and they are never consulted for identity.

`Build101Ok` returns 16 bytes: `10 00 65 00`, result `0` at `+4`, the user number
as a dword at `+8`. That dword is the client's own unique index.

## 4. The refusal text

`Build101Refused` sets result `12`, the only result the client renders from text we
choose, and puts the text at `+0xc`. The client shows it to the player and returns
to the login screen.

Keep it short and plain. The ones the launcher's paths produce:

| when | text |
| --- | --- |
| no launcher, or the frame was malformed | `Sign in from the launcher.` |
| ticket expired or already used | `Sign in again from the launcher.` |
| the server has no ticket store | `The sign-in service is not ready.` |

The literal `banned` in that text is special: the client takes its own ban path
instead of showing a message box. Do not use the word for anything else.

## 5. What the module does not do

* It does not read or write sockets, and does not decide when a connection ends.
* It does not touch the database: it hands you the statement and the mapping.
* It does not know the packet table, the channels or the room flows.
* It does not keep state between connections. The nonce and the identity live
  wherever the server already keeps per-connection state.

## 6. Build and prove it

```
g++ -std=c++17 -Wall -Wextra -O2 preauth.cpp preauth_selftest.cpp -o preauth_selftest
./preauth_selftest
```

The self-test checks the frame parser against a real `111` packet, the 36-byte
`112`, the exact 16 bytes of `Build101Ok`, and the length/text placement of
`Build101Refused`. It is the same file that ships; nothing in it is a stub.
