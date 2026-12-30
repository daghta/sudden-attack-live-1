# SAREVO launcher

The sign-in window, the pipe the client reads its identity from, and the relay
that carries the launch ticket to the game server. One executable, no runtime to
install, nothing written to the registry.

The client-side facts it depends on - the 0x30-byte block layout, the 20-character
limit on each field, the 111/112/113/101 handshake, the console variables it reads
its address from - are in [`../docs/02-launcher-and-handoff.md`](../docs/02-launcher-and-handoff.md),
each with the `CShell.dll` address it came from.

## What it needs next to it

```
SAREVO-Launcher.exe
launcher.ini
SuddenAttackFinal.exe      (the client, same folder unless game_exe says otherwise)
```

`launcher.ini`:

```ini
# Where the sign-in service is. Must be https:// unless allow_http=1 below.
login_url = https://game.example.com:8443/api/launch

# The client, relative to this folder unless the path is absolute.
game_exe = SuddenAttackFinal.exe
game_dir = .

# Only for a local test. Never on a server players can reach.
# allow_http = 1
```

The game server's address is **not** in this file: the sign-in response carries
`game_host` and `game_port`, so the operator changes one place, not every player's
folder.

## Build

Windows, CMake, MSVC:

```
cmake -S launcher -B build -A x64
cmake --build build --config Release
```

or run the `build-launcher` workflow, which produces the exe as a build artifact.

It also builds with MinGW-w64 if that is what is at hand:

```
x86_64-w64-mingw32-g++ -std=c++17 -municode -mwindows -O2 \
  -o SAREVO-Launcher.exe launcher/src/main.cpp \
  -lwinhttp -lws2_32 -lbcrypt -lcomctl32 -static
```

## What it does, and in what order

1. Reads `launcher.ini`.
2. Takes the account and the password and posts them to `login_url` over HTTPS.
3. On success: opens a local listening socket on `127.0.0.1`, builds the 0x30-byte
   block, writes it into a pipe, and starts the client with

   ```
   "SuddenAttackFinal.exe" +LoginPipe <handle> +UserNO <n> +GM 1
                           +ServerIP 127.0.0.1 +ServerPort <port>
   ```

   Only the read end of the pipe is inherited, through a
   `PROC_THREAD_ATTRIBUTE_HANDLE_LIST`, the same way the shipped launcher does it.
4. When the client connects to the local port, opens a connection to the game
   server and sends `RVPA 1 <ticket>` on it before any client byte, then copies
   bytes both ways without looking at them.
5. Waits for the client to exit, then closes the listeners.

## What the log shows

`launcher.log` next to the exe, and the same lines in the window:

* the sign-in result and the `user_no` (never the password, never the ticket)
* **the exact command line it passed to the client** - this is the first thing to
  read when the client cannot connect, because it shows the handle and the address
  it was given
* **the client's connection attempt** and what the game server answered to the
  ticket (`OK 1041`, `ERR expired`, or no answer)
* the client's exit code

If the client goes somewhere other than `127.0.0.1`, the log shows that nothing
ever connected, and the next thing to check is whether the client honoured
`+ServerIP` (see the caveat in the design doc, section 1.4).

## When the sign-in is refused

No ticket, no pipe, no client process. The window shows the message the service
sent - the server is the authority on why - and the button comes back. A rejected
password is not retried automatically; pressing the button again re-sends what is
in the fields and the service's rate limiter decides.

## What it is not

It is not anti-cheat and it does not try to be. It answers one question - which
account is this connection - and nothing inside the client is protected by it.
