# Running the deployed SAREVO client against GameServer

This is the checklist the run is measured against. The workflow
`.github/workflows/client-run.yml` follows it step for step, in this order, and
the job summary prints this list back with each step's outcome beside it.

One step per line. Each line says what the step produces and what consumes it,
so the chain can be checked without reading the workflow.

## Rules that decide the shape of the list

1. **The server, the helper and the client live in one runner step (S15).** The
   runner tears down a step's whole process tree when that step ends. Run
   52818047236 proved it: GameServer was listening on 12000 when its own step
   finished, and in the next step the helper's relay could not reach 12000
   because the server was gone. Splitting them does not produce a longer
   checklist, it produces a false negative.
2. **`source/` is edited only where the handshake needs it.** The client speaks
   111/112/113; the server answers it in `Player/State/Login/Init.cpp`, with the
   two packet structs and one query code that go with it. Nothing else under
   `source/` is touched. Nothing under `sql/` is edited: `003` and `004` are
   files this run applies, not files it changes.
3. **The helper is ours.** `tools/client-run/sa-helper.cpp` may change.
4. **A missing file must stop the run with a sentence that says so.** It must
   never look like a failed connection or a silent client.

## The client archive, in parts

The archive is 5,533,282,022 bytes, which is more than one release asset may
hold, so it lives in the private repository `daghta/sarevo-client`, release
`v1`, as three parts. S3 fetches them with `ARCHIVE_TOKEN`, checks each part's
size and SHA-256 against this table, joins them in order, then checks the joined
size and the RAR5 magic before S4 ever sees it. Any mismatch fails the step; a
truncated join is never extracted.

| part | bytes | sha256 |
| --- | --- | --- |
| part.00 | 1844427341 | 7d47c5d6b98e09d51d74f2bd81a3de781ef84fbd2f8693f7b2c9f985dc7bfed6 |
| part.01 | 1844427341 | 3474ab5ad8ca281326a36222b04cba82d0bacf93e8ead52b805a1c2f3c7f2876 |
| part.02 | 1844427340 | d5113d2efd95c42327a3db75f8cbfbb69bf84e8c361c7844e70a148f59d77c3a |
| joined | 5533282022 | first 8 bytes `52 61 72 21 1a 07 01 00` (RAR5) |

The source of the archive is the owner's Drive file id
`1Vz5n_XqBKwIQcLZRLc1r8xxpl_alSEG0`. Drive serves this runner an HTML quota page
instead of the file, which is why the parts exist. The Drive route is kept in S3
behind `CLIENT_ARCHIVE_SOURCE=drive` and is not the default.


## The no-ticket control, and what silence means

S15 opens with a scripted probe, not the client: it connects to the game server,
sends 111, reads the 112 nonce, then sends 113 with no launch ticket and expects
the refusal result 12. It is there so a ticketless connection cannot be mistaken
for a login later in the run.

Silence is not a pass. `Init::onPreAuthRequest` always answers 111 with 112, and
`Init::onPreAuthProof` answers 113 with a result either way - accepted, or
refused with "Sign in again from the launcher". So a server that says nothing to
111 has not refused the connection, it has stopped before the pre-auth path, and
the probe fails the step. The probe retries for about 80 seconds first, because a
listening socket is not a ready server: the port opens before the start-up
queries finish, and run 52914382189 lost its first probe in exactly that gap.


The probe sends the session trailer `10 10` after each packet, because that is
what a real client sends: the helper's relay of the client in run 52835781840
recorded its first bytes as `04 00 6f 00 10 10`, and the server's 112 as
`24 00 70 00 ... 10 10`. Without the trailer the frame never completes, the
server says nothing, and the session times out - which is exactly what run
52915819936 showed: eight attempts, no "PreAuth 111 received" line in dbg.txt,
and `OnTimeout` in Event.txt.

## Execution order

The steps run in this order, which is not their numbering: S1, S2, S6, S7 (the
server build), S14 (the helper build), S3, S4, S5 (fetch and extract the
client), S8-S13, S15, S16, S17. The two builds come first because neither needs
the client, and a build failure then costs seconds instead of ten minutes. The
numbers are kept as they are so the log, this file and earlier runs agree.


## The baseline: the room chain, run 52938311735

This is the first run in which the real client created a room and completed the
host handshake. Every later run is compared against this order.

Login as before - 111, 112, 113, SP_GS_MB_LOGIN with the ticket's account, 101,
LOGINED, 687, the result read, 106, 200, ten 201, 109, READY - and then:

| server | client | meaning |
| --- | --- | --- |
| | 203 | the client opens the room list |
| <== 203 | | the room list |
| <== 502 | | one user row |
| | | `Room Add R(0)`, `State LOBBY`, `Room Remove R(0)`, `Room Open R(10)` |
| <== 611 | | the ready answer, and the client goes to `State BUFFROOM` |
| <== 408 | | the host mandate: the host starts its own server and reports the port |
| | 687, 723 x4, 653, 690, 723 x4, 411, 653, 308 | the client's own traffic in the room |
| | 409 | the host reports its port |
| | | nothing further from either side until the window ends |

Two things that are NOT in it, and both are open:
- 653 arrives twice and is never answered. There is no 661, 662, 663 or 664 in
  Event.txt: the achievement blocks are answered from Lobby and Ready, and the
  client asks from BUFFROOM.
- No second TCP connection reaches the server. With MatchPort unset the 408
  carries the server's own Port, so a dial would appear as a second INIT
  session in Event.txt. There is none, which is either the host playing locally
  as designed or a missing connection - not yet decided.


### Known issue, two players only

Found by the room agent and deliberately not fixed yet: with a second player in
a lobby, the joiner receives the other players' user rows twice and the client's
own counter goes to -1. A single player is clean. Do not treat this as a mystery
when the first two-client run is made - it is known, it is recorded here, and it
is not a regression from the login or room work.


## The steps

| # | step | produces | consumed by |
| --- | --- | --- | --- |
| S1 | Checkout the repository | the checkout at `D:\a\sudden-attack-live-1\sudden-attack-live-1` | S7, S10, S11, S13, S14 |
| S2 | Print this checklist, then report the machine | the checklist in the log; disk free, 7-Zip version, video adapters, session id | nobody (evidence) |
| S3 | Download the client archive: three parts from the private repo release `daghta/sarevo-client@v1`, joined in order (the owner's Drive link stays behind `CLIENT_ARCHIVE_SOURCE=drive`) | `C:\sa-client\SAREVO-GameFull.rar`, exact size 5533282022, RAR5 magic printed; `RAR_PATH` | S4 |
| S4 | Extract the client | `C:\sa-client\unpack\SAREVO\...` via 7-Zip; per-folder sizes and total printed; `EXTRACT_MODE_USED` | S5, S15 |
| S5 | Record what the client tree looks like, then free the archive | SAREVO root listing, md5 of both `SuddenAttackFinal.exe` and both `CShell.dll`; the archive deleted | nobody (evidence) |
| S6 | Set up MSBuild | MSBuild on PATH | S7 |
| S7 | Build `Server.sln` Debug x86 v143 | `source/Server/Built/Debug/GameServer/GameServer.exe` | S13 |
| S8 | Install SQL Server 2022 Express, TCP on 1433 | a listening SQL Server on `127.0.0.1:1433` | S10, S11, S12 |
| S9 | Locate `sqlcmd.exe` | `SQLCMD` | S10, S11 |
| S10 | Create `LOW_DB` and `SALOGDB` and run the repo's scripts | both databases, schema, procedures, seed rows, and the launch-ticket procedures from `003_launch_ticket.sql` and `004_ticket_consume_by_ip.sql` | S11, S12, the server at runtime, the ticket chain in S15 |
| S11 | Seed the server row, account 1, and the two ticket accounts | the `ServerStatus` row for `127.0.0.1:12000`, `user_no` 1 in `MB_USR`, its `GM_CHARACTER` row, and `user_no` 1041 (`pilot@sa.test`) and 1042 (`wing@sa.test`) in `SA_USERS`, each with its `MB_USR` and `GM_CHARACTER` rows | the server at login, the sign-in service in S15 |
| S12 | Verify the ADO connection string the server will use | `DB_CONN`, the first provider that actually opens `LOW_DB` | S13 |
| S13 | Stage the run directory | `C:\sa-run\` with `GameServer.exe`, its DLLs, `libcomservice2.dll`, `Config.ini` (port, database, ten channels, and no `PreAuthUserNo` at all), `Table.ini`, `dbgwin.ps1` | S15 |
| S14 | Build the client helper, and install the sign-in service's dependencies | `C:\sa-run\sa-helper.exe`, then a search that prints where it was found and throws if it was not; `server/login/node_modules` with `mssql`, `express` and `express-rate-limit` | S15 |
| S15 | Run the server, the site and the client together | the whole client result, plus the ticket chain: a probe with no ticket being refused, two tickets the site issued in a known order, both rows before and after, both `SP_GS_MB_LOGIN` lines, and a loud failure if two clients land on one account; see S15.1 to S15.7 | S16, S17 |
| S16 | Upload the evidence | the `client-run-logs` artifact | whoever reads the run |
| S17 | Print this checklist with each step's outcome | the job summary | whoever reads the run |

### S15 inside the one step

| # | what happens | what it leaves behind |
| --- | --- | --- |
| S15.1 | Print every file in `C:\sa-run` with size and time; resolve `C:\sa-run\sa-helper.exe`, search the build output for it if it is not there, throw `THE HELPER IS MISSING ... This is not a client or server result.` if it is nowhere | `C:\sa-run\sa-helper.exe` known to exist |
| S15.2 | Start the OutputDebugString listener, then `GameServer.exe` with cwd `C:\sa-run`, stdout and stderr redirected, and wait for `12000` to listen (throws if the process exits or the port never listens) | `dbg.txt`, `stdout.txt`, `stderr.txt`, a listening server |
| S15.3 | Phase **direct**: write `sa-helper.ini`, start the helper, let it write the 0x30-byte block, aim the client at the relay, and watch the client for 100s: process alive, window title, every new TCP connection, modules | `sa-helper-direct.log`, `client-modules-direct.txt`, `client-error-direct.log`, new `Event.txt` lines |
| S15.4 | Phase **shim**: same, but the helper answers the client's own 111 with 112 and 113 with 101 (result 0), and relays everything else unchanged | `sa-helper-shim.log`, `client-error-shim.log`, new `Event.txt` lines |
| S15.5 | Stop the client after each phase and record `CLIENT_ALIVE_DIRECT` / `CLIENT_ALIVE_SHIM` | two flags for S17 |
| S15.6 | Stop the server and print `Event.txt`, `stdout.txt`, `stderr.txt` and `dbg.txt` in full | the server side of the evidence |
| S15.7 | Print the ticket chain: the probe's refusal, both of the site's answers, every `SA_LAUNCH_TICKET` row before and after, the server's own lines, every `SP_GS_MB_LOGIN` line, and the throw if two clients share one account | the proof that identity came from a ticket, and that two clients got two accounts |

## What counts as success

**The identity.** The run passes on one chain, and nothing else counts for it:

1. S15's probe connects with no ticket and is refused with 101 result 12 and the
   text from the server. That is the control: there is no default account.
2. The sign-in service answers `POST /api/launch` twice, for `pilot@sa.test`
   (1041) then `wing@sa.test` (1042), and `SA_LAUNCH_TICKET` holds both tickets
   against their user numbers and the address the requests came from,
   unconsumed, in that order.
3. The real client connects through the helper and gets past 111/112/113, and
   the row it consumes is the **oldest** unconsumed ticket for that address, by
   this server, at the address it sees.
4. The `SP_GS_MB_LOGIN` lines in `Event.txt` carry the user numbers the tickets
   carried - while the pipe block carried 1 and `Config.ini` carries no account
   at all. With two clients, the two numbers must differ: two clients that both
   land on 1041 are the swap this run exists to catch, and the run throws.

**The client.** The client process starts, is still alive at the end of its
window, and reaches the channel screen. Its own `error.log` says what it thought
of anything that went wrong.

**Failure that is still a result.** The client starts and dies: its own
`error.log` and `CrashLog.txt` say why, and that is a finding about the client or
the runner, not about the server.

**Not a result at all.** The helper missing, the archive not downloading, the
server not building, the database not seeding, the sign-in service not starting:
each of these stops the run with a sentence naming itself, and must never be
reported as anything the client did.
