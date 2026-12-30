# Flow 01 - login

Read from the deployed client: `SAREVO/game/CShell.dll`, 3,973,120 bytes, md5
`5467eece716992ec2b609c45b88ea035`, image base `0x10000000`. Section map used for every
address below: `.text` VMA `0x10001000` at file offset `0x400`, `.rdata` VMA `0x10259000` at
file offset `0x257800`.

Every value below was read out of that binary. Where the client is silent, the gap is written
as a gap and the flow stops there.

## The shape of it

The client does not send a login packet with a user name in it. It sends a four-byte request,
takes a 32-byte nonce from the server, and answers with a 384-byte RSA-3072 ciphertext that
contains the account id and a token it read out of the launcher's memory. The account id never
appears in clear on the wire.

    client -> 111   4 bytes    { 04 00 6F 00 }
    server -> 112   36 bytes   { 24 00 70 00 } + 32 random bytes
    client -> 113   388 bytes  { 84 01 71 00 } + 384 bytes RSA-OAEP-SHA256 ciphertext
    server -> 101   result byte at +4, index dword at +8, text at +0xc

## Where the credentials come from

1. The client reads the console variable `LoginPipe` (`0x1027b028`, read at `0x1015527c`).
2. The value must start with a digit and is parsed as an unsigned number (`0x101552af`-`0x101552c4`,
   `_strtoui64`). That number is a **pipe handle** inherited from the launcher, not a path and
   not a process id.
3. `GetFileType` on it must return 3 = `FILE_TYPE_PIPE` (`0x10155312`, compared at `0x10155318`).
4. `PeekNamedPipe` must report at least 0x30 bytes waiting (`0x10155335`, checked at `0x10155343`).
5. `ReadFile` must return exactly 0x30 bytes (`0x1015535a`, checked at `0x10155368`), then the
   handle is closed (`0x10155373`).
6. Two NUL-terminated strings come out of those 0x30 bytes: the first at offset 0 (must be
   non-empty, `0x10155379`), the second at offset 0x15 (`0x10155383`). Each must be shorter
   than 0x15 = 21 bytes (`0x101553e9`, `0x10155419`).
7. They are copied to `this+0x124d` (`0x101553fa`, 21 bytes) and `this+0x1262`
   (`0x10155426`, 21 bytes).

So the account id and the token arrive through a pipe the launcher fills. If `LoginPipe` is
missing, is not a pipe, or the read fails, the client shows
`Sign in with the updated launcher to play.` (`0x1027b834`) and stops.

The client never names these two strings. "account id" and "token" are this document's names
for them, not the client's.

### What fills the pipe (`SAREVO/Launcher.exe`, 3,128,832 bytes, md5
`af1121a6b4bcba2b43b662307763d6b7`)

The launcher imports `CreatePipe`, `CreateProcessW` and `WriteFile`, and it builds the client's
command line out of these literals: ` +LoginPipe ` (`0x41e328`), `" +UserNO ` (`0x41e344`) and
` +GM 1` (`0x41e35c`). So it creates a pipe, starts the client with the read handle on the
command line, and writes the 0x30-byte block into it.

The launcher gets the account from a remote service over WinHTTP: it carries the base
`http://84.247.153.220` (`0x41d458`, wide) and the paths `/launcher_api.php`, `/patch_api.php`,
`/register_api.php`, `/login_api.php`, plus the message `Couldn't prepare the game sign-in.
Check your login details.` The account and password are therefore supplied by the player and
validated by that service, and the token comes back from it.

The launcher imports no socket API at all - only WinHTTP - so it never opens a raw TCP
connection anywhere, and it contains no `PREAUTH` string.

## 111 - the request

Built at `0x10155435` as the dword `0x006F0004` (length 4, command 111) and sent at
`0x1015546e` with length 4 through `0x10233280` on the socket object at `this+0x190`. It sets
`this+0x1238 = 1` (`0x10155473`) to mark that the request went out. The send only happens if
`this+0x1234` is non-zero (`0x1015543c`).

## 112 - the nonce, and 113 - the answer

112 is dispatched from the pre-login dispatcher at `0x10155510` (command word at packet+2,
case 112 -> `0x10155589`) into `0x1015ed30`.

`0x1015ed30` refuses to run unless `this+0x1238` is set and the token at `this+0x1262` is
non-empty (`0x1015ed65`, `0x1015ed72`). It requires the packet length word to be `0x24`
(`0x1015ede7`) and copies 32 bytes from packet+4 and packet+0x14 into a local buffer.

The plaintext it then assembles is 155 bytes, in this order (offsets are from the start of the
local buffer at `-0x2c8(%ebp)`, which is zeroed with 0x9b bytes at `0x1015ed7f`):

| offset | size | contents | written at |
| --- | --- | --- | --- |
| 0x00 | 32 | the nonce from 112 | `0x1015edf1`, `0x1015ee02` |
| 0x20 | 21 | account id from `this+0x124d` | `0x1015ee06` |
| 0x35 | 21 | token from `this+0x1262` | `0x1015ee50` |
| 0x4a | 65 | a string the client obtains at `0x100091f0` -> `0x100c5130` | `0x1015ee90` |
| 0x8b | 16 | a string from a virtual call on `this+0x594` with `this+0x768` | `0x1015eedd` |

What the two unnamed strings are is not established. They are part of the ciphertext, so the
server does not have to interpret them to accept a login.

The encryption:

* `0x1015ef4e` copies a 411-byte key blob from `0x1027aa18` into a local.
* `0x1015ef70` opens the RSA algorithm provider (`L"RSA"` at `0x1027abb8`).
* `0x1015ef9f` imports it as `L"RSAPUBLICBLOB"` (`0x1027b184`), 411 bytes (`0x1015f00f`
  region).
* `0x1015f00f` calls `BCryptEncrypt` (imported from `bcrypt.dll`) with: input the 155-byte
  buffer, input length `0x11b` = 283, output buffer `0x180` = 384 bytes, flags 4 = OAEP, and
  the padding info `{ L"SHA256" (0x1027ad30), NULL, 0 }`.
* It requires the produced length to be exactly 0x180 (`0x1015f018`).

The key blob at `0x1027aa18`, parsed as `BCRYPT_RSAKEY_BLOB`:

| field | value |
| --- | --- |
| magic | `0x31415352` (`RSA1`, public key) |
| bit length | 3072 |
| public exponent | 3 bytes, `010001` (65537) |
| modulus | 384 bytes, `c0b0ab028cb339d13596589bd79b9224f058e3d10d188055b34765907048c4be` ... `ca658bba93e061a07ba2ab2046fdfadd47fc9daf1f08ce777aec42ba30396879` |

The header is then written as `0x710184` at `0x1015f024` (length 388, command 113) and the
packet is sent at `0x1015f074` with length 388, again only when `this+0x1234` is non-zero.

One quirk worth recording: the plaintext buffer is zeroed to 155 bytes but 283 bytes are
encrypted, so bytes 155-282 come from whatever was already on the stack. A server that
decrypts must read only the first 155 bytes.

## 101 - the reply

Dispatched from `0x10155510` (case 101 -> `0x10155594`) into `0x1015f180`.

| offset | size | field | read at |
| --- | --- | --- | --- |
| 0x000 | 2 | length | frame parser |
| 0x002 | 2 | command = 101 | frame parser |
| 0x004 | 1 | result code, 0..12 | `0x1015f1d7`, switch table `0x1015f494` |
| 0x005 | 3 | padding | - |
| 0x008 | 4 | index | `0x1015f21d`, logged as `[NETWORK] My Unique Index: %d` |
| 0x00c | 201 | text, NUL padded | `0x1015f30b`, compared with `banned` (`0x1027b850`) |

Result 0 sets the index and shows `Please wait.` (`0x1027b840`). Result 12 is the banned case.
Results above 12 fall through to the generic path at `0x1015f347`.

## What the client accepts before login

The same dispatcher at `0x10155510` answers only these commands in the pre-login state:
101, 102, 104, 106, 107, 109, 110, 112, 200, 201, 203, 207. Everything else, including 103,
105, 108, 111, 113 and above, goes to the unknown-command path at `0x1015a60f`. A server that
sends anything else before login is talking to a client that will not read it.

## The server definition written from this

`packets/login.h` carries the four packets with these offsets. What the server has to do:

1. Accept 4 bytes of 111 on a fresh connection. Answer with 36 bytes: length `0x24`, command
   112, 32 random bytes. Keep the 32 bytes.
2. Accept 388 bytes of 113, length `0x184`, command `0x71`. The 384-byte payload is
   RSA-3072-OAEP-SHA256 to the public key above. Decrypting it needs the matching **private**
   key, which is not in the client.
3. After a successful decrypt, the first 32 bytes of the plaintext must equal the nonce that
   was sent, bytes 32-52 are the account id and bytes 53-73 the token.
4. Answer with 101: result at +4, index at +8, text at +0xc.

## Gaps

1. **The private key.** The client encrypts to a 3072-bit public key it carries. Nothing in the
   client can decrypt the result, and the private half is not in the client. It is not in the
   rest of the distribution either:
   * `SAREVO/Launcher.exe` imports no `bcrypt`, and from `CRYPT32` only `CryptProtectMemory` /
     `CryptUnprotectMemory` (DPAPI), so it holds no RSA and no decrypt path.
   * `SAREVO/server.dll` (624,128 bytes) imports no crypto at all - `WINMM`, `WSOCK32`,
     `ole32` - and its strings are Lithtech engine bindings, so it is an engine component, not
     an auth component.
   * `SAREVO/helper.exe` (28,160 bytes) imports no crypto.
   So the login flow cannot be completed by a server we write until the private key comes from
   the party that runs `http://84.247.153.220`, or the client's key blob is replaced.
2. **What the token means.** The second string is passed to the server inside the ciphertext
   and the client does nothing else with it. Whether the server is meant to validate it
   against something, and against what, is not in the client. It comes back from
   `/login_api.php` on the remote service.
3. **The two unnamed strings** at plaintext 0x4a and 0x8b. They are sent, but what they carry is
   not established.

## What `revo/revo-login.patch.b64` did about this

That patch did not have the key, and it says so in its own header: the 384 bytes are not
decrypted because "this server has no key for them". It replaced identity with a PREAUTH line
written to port+2 by the launcher. That cannot work against this launcher: it imports no socket
API at all (only WinHTTP), carries no `PREAUTH` string, and passes the credentials to the
client through a pipe. So the patch's 111/112/113/101 shapes match the client, but its identity
path is a guess that the shipped launcher cannot satisfy.

## What the root copy does instead, for the record

`SAREVO/CShell.dll` (4,669,440 bytes, md5 `4d06d83cb2f4939b7a9e690e5b2390e1`) is a different
build with a completely different login: it sends command 100, 636 bytes - length WORD at 0,
command at 2, IP[17] at 4, account id[13] at 0x15, `hwid=%s|%s`[601] at 0x22 - and takes 101
back with the same reply layout as above. It has no 111, no RSA and no `LoginPipe`. That flow
is not the client this project deploys and none of its addresses apply here.

## What the preauth module changes (relayed from the module's author, 29 Dec 2026)

This section is not read from the client. It records the design of `server/preauth/`
(`preauth.h`, `preauth.cpp`) as its author described it, so the login flow has a documented
identity path. It has not been verified against the module's source here.

- The module is plain standard C++, compiles at C++11 and C++14 with `-Wall -Wextra`, and fits
  the server's v143 x86 build as-is. `preauth_testsrv.cpp` and `preauth_test.js` are the Linux
  harness and are not part of the Windows build.
- It is recognised by marker, in the `DataType` branch of `SessionGate.cpp` at line 403, before
  the `CPacket` cast at line 410. The marker is `52 56 50 41 20` (`RVPA `), then `1`, a space, 64
  lowercase hex characters and `\n` - 72 bytes at offset 0. Anything else returns
  `is_preauth = false` and falls through to the cast untouched, with nothing consumed.
- A real client cannot collide with it: its header is `{u16 length, u16 command}`, and matching
  the marker would need length 22162 with command 16720.
- The 384 bytes of 113 are never decrypted. Identity comes from the ticket instead, and a session
  flag is set when the ticket is accepted. Then command 113 with the flag gets 101 success
  carrying the ticket's `user_no`; without it, 101 with result 12 and the text
  `Sign in again from the launcher.` Command 111 always gets the 112 nonce, so a bare client
  still completes a handshake and then gets a refusal it can read.

That resolves gap 1 above for a working login: the private key is no longer needed, because the
ciphertext is carried and discarded. Gap 2 (what the token means) stops being a blocker for the
same reason - this design never reads it. Gap 3 (the two unnamed strings at plaintext 0x4a and
0x8b) stays open but no longer blocks anything.

Cross-check on the client side: result 12 is inside the client's own switch range of 0 to 12
(`0x1015f494`), and the text at `+0xc` is what the client displays (`0x1015f30b`), so a refusal
built this way is a code the client already knows how to show.
