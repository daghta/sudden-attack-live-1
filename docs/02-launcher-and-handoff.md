# Flow 02 - the launcher, the login service, and the handoff to the game server

Every client-side value below was read out of the deployed client binary, not out of the
2009 source and not out of memory. Each row carries the client address it came from.

## The binary these addresses belong to

| | |
| --- | --- |
| file | `SAREVO/game/CShell.dll` inside `SAREVO-GameFull.rar` |
| size | 3,973,120 bytes |
| md5 | `5467eece716992ec2b609c45b88ea035` |
| image base | `0x10000000` |
| `.text` | VMA `0x10001000`, file offset `0x400` |
| `.rdata` | VMA `0x10259000`, file offset `0x257800` |
| `.data` | VMA `0x102ab000`, file offset `0x2a9800` |

(The `packets/README.md` in this repository used to record this md5 as `5467cece...`. That was
a typo; it has been corrected, and the README now carries `5467eece716992ec2b609c45b88ea035`,
the value the binary actually hashes to.)

---

## 1. What the client does

### 1.1 The pipe block: the authoritative layout

The login kickoff function is at `0x101551b0`. It reads a console variable named
`LoginPipe` (`0x1015527c` pushes the string at `0x1027b028`), takes its value as a decimal
number and treats it as a **pipe handle**:

| step | address | what it does |
| --- | --- | --- |
| read the variable | `0x1015527c` | console interface `FindVariable("LoginPipe")`, then `GetString` at `0x1015529d` |
| parse it | `0x101552c4` | `_strtoui64(value, &end, 10)`; the whole string must be consumed (`0x101552f7`), non-zero, not `0xffffffff` |
| it must be a pipe | `0x10155312` | `GetFileType(h)` must return `3` (`FILE_TYPE_PIPE`), compared at `0x10155318` |
| bytes must be waiting | `0x10155335` | `PeekNamedPipe(h, NULL, 0, NULL, &avail, NULL)`, `avail` must be `>= 0x30` (`0x10155343`) |
| read them | `0x1015535a` | `ReadFile(h, buf, 0x30, &read, NULL)`; `read` must equal `0x30` (`0x10155368`) |
| close | `0x10155373` | `CloseHandle(h)` |
| field 0 must exist | `0x10155379` | `buf[0x00] != 0` |
| field 1 must exist | `0x10155383` | `buf[0x15] != 0` |
| field 0 must terminate | `0x1015538d` | `memchr(buf + 0x00, 0, 0x15) != NULL` |
| field 1 must terminate | `0x101553a5` | `memchr(buf + 0x15, 0, 0x15) != NULL` |
| length checks | `0x101553e9`, `0x10155419` | `strlen(field) < 0x15` for both; 21 or more is refused |
| copy out | `0x10155401`, `0x1015542d` | `memcpy(this + 0x124d, field0, len+1)`, `memcpy(this + 0x1262, field1, len+1)` |

So the block the launcher writes is exactly 0x30 bytes:

| offset | size | content | who enforces it |
| --- | --- | --- | --- |
| `0x00` | up to 21 | user number, decimal ASCII, NUL-terminated | `0x10155379`, `0x1015538d`, `0x101553e9` |
| `0x15` | up to 21 | second string, NUL-terminated, never empty | `0x10155383`, `0x101553a5`, `0x10155419` |
| `0x2a` | 6 | **not read by the client at all** | - |

Two consequences that decide our design:

1. **Each field is at most 20 characters.** The account identity the client carries cannot
   be an email address; it is the numeric user number. Our token for the wire handshake
   (section 3) is 64 hex characters and therefore **cannot** go in this block; the block
   carries a short separate value that the client only echoes into the encrypted payload.
2. The client closes the handle itself (`0x10155373`), so the launcher must also close its
   own copy, and must not reuse the handle afterwards.

If the block is missing or malformed, the kickoff function returns 0 and the caller shows
the string at `0x1027b034`: **"Sign in with the updated launcher to play."** That is the
client's only response to a launcher that did not hand it a pipe.

### 1.2 The handshake the client runs

Immediately after a successful read the client builds command 111 and sends it when the
connection is up: the dword `0x006F0004` (length 4, command 111) is stored at `0x10155435`
and sent at `0x10155468`.

The reply, command 112, is handled at `0x1015ed30`:

| step | address | what it does |
| --- | --- | --- |
| state | `0x1015ed65` | the "login sent" byte at `this+0x1238` must be set |
| state | `0x1015ed72` | the second block string at `this+0x1262` must be non-empty |
| length | `0x1015ede7` | the incoming word must be `0x24` (36) |
| nonce | `0x1015edf1`, `0x1015ee02` | copies 16 bytes from `+0x04` and 16 from `+0x14` |

It then builds command 113:

| plaintext offset | content | address |
| --- | --- | --- |
| `0x00` | the 32-byte nonce from 112 | `0x1015edf1` |
| `0x20` | block field 0 (user number) | `0x1015ee48` |
| `0x35` | block field 1 | `0x1015ee88` |
| `0x4a` | a string of up to 64 characters from the client | `0x1015eed5` |
| `0x8b` | a string of up to 15 characters from the client | later copy |

and encrypts it: `BCryptOpenAlgorithmProvider(&h, L"RSA", ...)` at `0x1015ef70` (string at
`0x1027abb8`), `BCryptImportKeyPair(h, NULL, L"RSAPUBLICBLOB", &k, blob, 0x19b, 0)` at
`0x1015ef92` (type string at `0x1027b184`, blob at `0x1027aa18`), and `BCryptEncrypt` at
`0x1015f00f` with `BCRYPT_PAD_OAEP` (flags `4`) and `BCRYPT_OAEP_PADDING_INFO{pszAlgId =
L"SHA256"}` at `0x1027ad30`. Output 384 bytes, required to be exactly `0x180`
(`0x1015f018`). The packet header `0x00710184` (length 388, command 113) is written at
`0x1015f024` and the packet sent at `0x1015f074`.

The key blob is 411 bytes: a `BCRYPT_RSAKEY_BLOB` header, a 3-byte exponent and a 384-byte
modulus, i.e. a **3072-bit** public key. The distribution contains only the public half.

**This is why the server cannot learn the account from 113.** The account and the second
string are in the plaintext, but the plaintext is encrypted to a key we do not have. The
server must not pretend otherwise, and must not try to correlate the 384 bytes with
anything.

### 1.3 The 101 reply the client accepts

Command 101 is handled at `0x1015f180`. On arrival the client wipes the block fields from
memory (`0x1015f195`, `0x1015f1b0`) and clears the "login sent" byte (`0x1015f1bb`), then
reads **the result byte at `+0x04`** (`0x1015f1d7`) and jumps through a 13-entry table at
`0x1015f494` for values 0 to 12.

| result | client address | what the client does |
| --- | --- | --- |
| `0` | `0x1015f201` | success: takes **the dword at `+0x08`** as its unique index (`0x1015f21d`, log string "My Unique Index: %d" at `0x1027b820`), shows "Please wait." (`0x1027b840`), continues to the channel flow |
| `1`, `2` | `0x1015f267` | shows message id `0x1a` and returns to the login screen |
| `3` | `0x1015f286` | shows message id `0xb3` |
| `4` | `0x1015f2a8` | shows message id `0x0a` |
| `5`..`8`, `11` | `0x1015f347` | default path: tears the connection down |
| `9` | `0x1015f2c7` | shows message id `0xb4` |
| `10` | `0x1015f2e9` | shows message id `0xb5` |
| `12` | `0x1015f30b` | **shows the NUL-terminated text at `+0x0c` to the player** (`0x1015f32b`); if that text contains the literal `banned` (`0x1027b850`, tested with `strstr` at `0x1015f318`) it takes the ban path at `0x101545f0` instead |

So the reply packet is: word length, word `101`, byte result at `+4`, three bytes of
padding, dword unique index at `+8`, text at `+0xc`. A 16-byte packet
(`0x0010`, `0x65`) with result 0 and the user number at `+8` is enough for success; the text
is only read for result 12.

Result 12 is the one we want for refusals: it is the only result the client renders from
text we choose.

### 1.4 Where the client takes its server address from

The client reads the address as console variables, exactly as it reads `LoginPipe`:
`ServerIP` at `0x102738e4` (`0x100eee7b`) and `ServerPort` at `0x102738f0` (`0x100eee90`),
the port converted to a word at `0x100eef15`. A missing `ServerIP` produces the error string
at `0x102738fc`.

Because `LoginPipe` itself arrives as a command-line `+Name value` argument, the launcher
can set these the same way: `+ServerIP 127.0.0.1 +ServerPort <port>`. **This is what makes
the design in section 3 possible at all.**

One caveat, stated as a caveat: that the shipped launcher passes `+LoginPipe` and the client
reads it as a console variable (`0x1015527c`) is read out of both binaries, but the console
variable parser itself has not been read. So "`+ServerIP` on the command line sets the
variable" is an inference from the same mechanism, not a verified fact, and it is the first
thing to confirm on the first run. If it turns out not to hold, the fallback is the client's
config file, and if the address turns out to be baked in, the relay cannot be aimed and this
design does not work as written.

---

## 2. What we build

Three pieces, one identity:

| piece | where it runs | what it owns |
| --- | --- | --- |
| the launcher | the player's Windows machine | the dialog, the login call, the pipe, the relay, starting the client |
| the login service | the operator's server, HTTPS | accounts and passwords, the launch ticket |
| the game server | the operator's server | the 111/112/113/101 handshake, the player's session |

The account store is the one that already exists: `SA_USERS` (the registration site's table,
`pbkdf2-sha256`, 210,000 iterations over `sha256(password)`) with the `MB_USR` row the game
reads, keyed by `user_no`. One row, one number, used by both the login service and the game
server. There is no second identity.

### 2.1 The launcher

A single Win32 executable, C++ with MSVC, no runtime dependency beyond the system DLLs
(`winhttp.dll`, `ws2_32.dll`, and `bcrypt.dll` for the 20-character value that goes in the
block's second field - the launcher does no crypto of its own beyond that).

1. Two fields, account and password, and one button. Nothing else is required to play.
2. On the button: `POST /api/launch` over HTTPS with `account` and `password`.
3. On success the response carries `user_no`, `ticket`, `expires_in`, `game_host`,
   `game_port`.
4. `CreatePipe` with a `SECURITY_ATTRIBUTES` whose `bInheritHandle` is TRUE; the read end
   inherits, the write end does not.
5. Build the 0x30 block: `user_no` as decimal ASCII at `0x00`, a 20-character client string
   at `0x15`, zero everywhere else.
6. `WriteFile` exactly 0x30 bytes and require `written == 0x30`, then zero the block and
   close both ends - the same order the shipped launcher uses (block built at `0x40eb4f`,
   `WriteFile` at `0x40ebb0`, `written` checked at `0x40ebba`, buffer zeroed at `0x40ebd1`,
   handles closed at `0x40ebeb`/`0x40ec02`).
7. Listen on `127.0.0.1` on an ephemeral port.
8. Give the child exactly one inherited handle, the way the shipped launcher does:
   `InitializeProcThreadAttributeList` (`0x40ec8b`), `UpdateProcThreadAttribute` with
   `0x00020002` = `PROC_THREAD_ATTRIBUTE_HANDLE_LIST` (`0x40ecae`), and the handle written as
   decimal digits (the divide-by-ten at `0x40ecc6`).
9. `CreateProcessW` (`0x40f270`) with `"... +LoginPipe <decimal read handle> +UserNO
   <user_no> +GM 1 +ServerIP 127.0.0.1 +ServerPort <local port>"`. The three argument
   literals the shipped launcher uses are at `0x41e328`, `0x41e344` and `0x41e35c`.
10. When the client connects: open a connection to `game_host:game_port`, send the preauth
   frame (section 3.4), read the one-line reply, then copy bytes both ways until either
   side closes.

The launcher holds the password only for the length of the login call and the dialog's own
buffer; it never writes it to disk and never logs it.

### 2.2 The login service

The existing registration service gains one endpoint:

```
POST /api/launch        (form-encoded: account, password)
  200 { ok: true, user_no: "1041", ticket: "<64 hex>", expires_in: 180,
        game_host: "1.2.3.4", game_port: 10000 }
  xxx { ok: false, code: "bad_credentials", message: "<Arabic, for the player>",
        message_en: "<English, for the launcher's log>" }
```

| HTTP | `code` | what happened |
| --- | --- | --- |
| 400 | `bad_input` | the account or the password is not usable |
| 401 | `bad_credentials` | wrong password, or no such account (the same answer to both) |
| 403 | `not_verified` | the account never confirmed its email |
| 403 | `banned` | the account is banned |
| 429 | `rate_limited` | too many attempts for this account or this address |
| 500 | `service_unavailable` | the database is not answering |
| 500 | `bad_user_no` | the account number does not fit the client's 20 characters |
| 500 | `account_not_ready` | the game rows could not be created |

The player sees `message`, which is Arabic like the rest of the window. The log
keeps `code` and `message_en`, which are for us. The launcher never invents a
reason of its own for a refusal - the service is the authority on why.

* password check: the same `pbkdf2-sha256` comparison the registration site already uses, so
  the same password works in both places;
* on success: make sure the `MB_USR` row for this `user_no` exists (the stored procedure
  `09_accounts_schema.sql` already does this), then mint a ticket;
* the ticket is 32 random bytes from the platform CSPRNG, sent to the launcher as 64 hex
  characters, stored **only as its SHA-256**;
* rate limit: per account and per source address, the same shape as the existing
  `/api/login` limiter;
* the endpoint must be served over TLS. The launcher refuses to send a password to an
  `http://` URL.

### 2.3 The game server

On accept, before anything else, the server peeks the first bytes of the connection:

* `RVPA ` - a launcher preauth frame (section 3.4). Answer it, then continue with the normal
  protocol on the same connection;
* anything else - a bare client. The handshake is still answered, but the connection is
  marked unauthenticated and refused at 101.

Then, per connection:

| in | out | what the server does |
| --- | --- | --- |
| 111, length 4 | 112, length 36, command `0x70`, 32 random bytes at `+4` | remember the nonce against the connection |
| 113, length 388 | 101 | authenticated: result 0 at `+4`, `user_no` as a dword at `+8`. Not authenticated: result 12 at `+4` and a message at `+0xc` |
| 687, length 52 | none | hand over to the channel flow |

The 384 bytes of 113 are read for their length and then dropped. They are never decrypted,
never stored and never hashed for identity.

---

## 3. The handoff: a ticket bound to a connection

### 3.1 Why not a claim

The launcher runs on the player's machine. Anything it says about who it is can be said by a
modified launcher, which is exactly the attack the user named. So the launcher asserts
nothing: it presents a value that only our server could have produced, and the server reads
the identity from its own record of having produced it.

### 3.2 Why not address and time

Matching "a login from this address in the last two minutes" is not a proof either. Two
players behind one NAT can be swapped by ordering, and on a mobile network the address is
shared by strangers. It is a correlation, not a credential.

### 3.3 The ticket

| property | value |
| --- | --- |
| minted by | the login service, only after a successful password check |
| stored | `SA_LAUNCH_TICKET`: `user_no`, `token_hash` (SHA-256 of the ticket), `created_at`, `expires_at`, `consumed_at`, `consumed_ip` |
| lifetime | 180 seconds from issue (configurable) |
| uses | one |
| what the launcher can do with it | present it once, on one connection |

Consumption is a single statement, so two connections racing for the same ticket cannot both
win:

```sql
UPDATE dbo.SA_LAUNCH_TICKET
   SET consumed_at = SYSUTCDATETIME(), consumed_ip = @ip
 OUTPUT inserted.user_no
 WHERE token_hash = @hash
   AND consumed_at IS NULL
   AND expires_at > SYSUTCDATETIME();
```

No row back means: unknown ticket, expired ticket, or already used - all the same answer to
the caller, and all of them a refusal.

### 3.4 The frame, and why the connection is the thing that carries it

```
launcher -> game server, first bytes on the connection:
    RVPA 1 <64 hex characters>\n
game server -> launcher:
    OK <user_no>\n        or        ERR <reason>\n
```

The launcher sends this on the connection it opened for the client, **before any byte of the
client's traffic**, and then copies bytes in both directions without looking at them. From
the server's side the identity is a property of that TCP connection, established once, and
nothing later in the stream can change it.

This is why the launcher points the client at `127.0.0.1` (section 1.4): the client's own
socket is not something the launcher can write a token into, because the client opens it
itself. Relaying is the only way to put the token on the same connection the client will
use, and the client's address being a console variable is what makes the relay aimable.

### 3.5 What a stranger cannot do

| attempt | result |
| --- | --- |
| run a modified launcher and claim another player's number | there is nothing to claim: `user_no` comes from the ticket row, not from the frame |
| mint a ticket | the minting path is behind the password check; there is no endpoint that takes a `user_no` and returns a ticket |
| replay an old frame | the ticket is consumed on first use and dead after 180 seconds |
| guess a ticket | 256 bits, and guessing is rate-limited at the connection level |
| connect with no launcher at all | refused at 101 with a readable message |

An injected launcher can still be the account it authenticated as. That is the limit of any
launcher-side design, and it is the right limit: the attack gains the attacker nothing it
could not get by logging in.

### 3.6 What this does not cover

Stated plainly, because the design must not read as more than it is:

* **It protects identity, not the game.** A player who has authenticated can still run a
  modified client. Cheating inside the client is a separate problem, and the launcher is not
  the defence against it.
* **The ticket is a bearer secret on the wire.** Between the launcher and the game server it
  travels in plaintext TCP. An on-path attacker can race the player for it. Because it is
  single use, the loser of that race is refused, not taken over - but the winner is inside.
  TLS on the preauth frame would close this, and is not worth the complexity before the
  thing works.
* **The relay is in the data path.** If it stalls, the player's connection stalls. It is a
  two-socket copy loop with no processing, and if it dies the player sees a disconnect, the
  same as a network drop.
* **Account sharing still works.** A player can hand their credentials to a friend. Nothing
  in an unpatched client can prevent that.
* **Only the lobby connection is covered.** The client also opens `ServerPort + 1` for its
  connection-type check, and the match connection is opened to whatever address the server
  sends in 408. Those connections carry no ticket in this design. How the match connection
  is authenticated is flow 4's problem, and this document does not pretend to have solved
  it.

---

## 4. Failure paths

| situation | what happens | what the player sees |
| --- | --- | --- |
| wrong password | the login service answers 401, no ticket is minted, no pipe is created, the client is never started | the service's message in the launcher window |
| account not activated / banned | 403, same handling | the service's message |
| login service unreachable | the launcher stops, keeps the window open and re-enables the button; it does not retry on its own | the launcher's own message and the button; the client is never started |
| ticket expired (the player left the launcher sitting) | the client connects, the preauth is refused, the server answers 113 with result 12 | the client shows the text from `+0xc`, then returns to the login screen; the launcher offers "sign in again" |
| ticket reused (double click, or a second client) | the first connection consumed it; the second is refused at preauth | same as above; the first session is untouched |
| launcher authenticated, client never connects | the ticket expires unused; nothing else is created | nothing; the launcher's window is still open |
| two clients, one ticket | the first connection to present it wins; the second is refused | the loser sees the refusal message |
| game server unreachable after a successful login | the relay cannot connect; it closes the client's socket | "Could not reach the game server"; the ticket expires unused |
| client started without a pipe (someone runs the exe directly) | the client itself stops with its own message at `0x1027b034` | "Sign in with the updated launcher to play." |
| direct connection to the game port, no launcher | the handshake is answered, the connection is unauthenticated, 113 gets result 12 | our message, then the login screen |
| the relay dies mid-session | the connection drops | a disconnect, exactly as a network failure |

---

## 5. When the login service says no

The launcher's rule is one line: **no ticket, no pipe, no client process.**

* It shows the service's own message, not a message of its own invention, so the reason the
  player sees is the reason the server gave.
* It does not create the pipe, does not start the client, and does not fall back to starting
  the client anyway. A client started without a valid block stops immediately with "Sign in
  with the updated launcher to play.", which tells the player nothing and looks like a crash.
* It does not retry a rejected password automatically. The retry button re-sends what is in
  the fields; the service's rate limiter decides whether it is allowed.
* It logs the HTTP status and the message, never the password and never the ticket.
* If the credentials were accepted but the game server cannot be reached, it says so and
  leaves the ticket to expire; it does not mint a second one behind the player's back.

---

## 6. Open items

1. ~~`packets/README.md` md5 typo (`5467cece` -> `5467eece`).~~ Corrected: the README now
   carries `5467eece716992ec2b609c45b88ea035`, the value the binary hashes to.
2. The `user_no` in the block is limited to 20 characters by `0x101553e9`; the account table's
   identity column is an `INT`, so this is satisfied - but any future identity scheme must
   stay within that limit.
3. The second block string is never read by our server. It exists because the client refuses
   an empty one (`0x10155383`, `0x1015ed72`).
4. Message ids `0x1a`, `0xb3`, `0x0a`, `0xb4`, `0xb5` are the client's own localised strings;
   their text has not been resolved yet, which is why refusals use result 12 and our own
   text instead.

---

## 7. What the game server does today

Sections 2.3, 3 and 4 describe the design the launcher will complete. What is in
the server now is the smallest piece of it that gives a player their own account,
and it is worth being exact about which piece that is.

| | |
| --- | --- |
| `111` | answered with `112`, as in section 1.2 |
| `113` | the identity of the connection is decided here, before anything else |
| identity | the oldest unconsumed launch ticket the site issued for the address this server sees on the socket, inside 180 seconds (oldest first is a test convenience, not a fix - see "The by-address hole") |
| no ticket | `101` with result 12 and `Sign in again from the launcher.`, then the connection is closed |
| where the account comes from | `SA_ConsumeLaunchTicketByIp`, one statement, answering `rtn` 0 and `user_no` |
| what the client sends | nothing that decides it: the 384 bytes of 113 are never decrypted, and the user number in the pipe block is not read |

The `RVPA` frame in section 3.4 is **not** in use: nothing sends it, because the
launcher does not exist yet. When it does, the frame replaces the address as the
thing that carries the ticket, and `SA_ConsumeLaunchTicket` (by token hash, in
`003_launch_ticket.sql`) replaces the by-address procedure. The two can coexist:
a connection that presents a frame is authenticated by it, and one that does not
is refused rather than guessed at.

### The by-address hole

**Someone behind the same NAT as a player can take that player's unconsumed
ticket inside the 180 seconds, and with it the player's account.** That is a
security hole in this route, not only a test problem, and it is on the record
here so it is not just in a conversation.

The shape of it: two players behind one router, or on one mobile carrier's NAT,
share an address. Both are candidates for the same ticket, and nothing on the
connection says which of them is which.

What it would take to close: the ticket has to travel on the connection the
client itself will use, which is the launcher's relay and the one-line `RVPA`
frame - a connection the launcher owns, before any client byte. That needs the
launcher. A shorter window narrows the race and does not remove it, and a
per-account lock does not help, because the two players are different accounts.

### The order, and why it is oldest first

`SA_ConsumeLaunchTicketByIp` takes `created_at ASC`, so the first connection from
an address takes the first ticket minted for it and the second takes the next.
That is a **test convenience, not a fix**. It makes a two-client run on one
machine deterministic, because the tickets are minted in a known order and the
clients are started in that order.

It does not bind, and it is wrong when the orders disagree: A signs in, B signs
in, B's client connects first, and B takes A's account. It also hands an
orphaned ticket (signed in, never connected) to the next player who connects,
which newest-first did not do. Ordering cannot stand in for binding; only the
frame can.

### The window

Both numbers are 180 seconds and they should stay together: the site's
`TICKET_TTL` in `server/login` and `s_nTicketWindowSeconds` in
`Player/State/Login/Init.h`, with the procedure's own default in
`004_ticket_consume_by_ip.sql` matching. `expires_at` is what actually bounds a
ticket; the window is a second bound of the same length, so a ticket is not
usable for a minute less than it claims.
