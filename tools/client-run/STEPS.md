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

## The steps

| # | step | produces | consumed by |
| --- | --- | --- | --- |
| S1 | Checkout the repository | the checkout at `D:\a\sudden-attack-live-1\sudden-attack-live-1` | S7, S10, S11, S13, S14 |
| S2 | Print this checklist, then report the machine | the checklist in the log; disk free, 7-Zip version, video adapters, session id | nobody (evidence) |
| S3 | Download the client archive from the owner's Drive link | `C:\sa-client\SAREVO-GameFull.rar`, exact size 5533282022, first 8 bytes printed; `RAR_PATH` | S4 |
| S4 | Extract the client | `C:\sa-client\unpack\SAREVO\...` via 7-Zip; per-folder sizes and total printed; `EXTRACT_MODE_USED` | S5, S15 |
| S5 | Record what the client tree looks like, then free the archive | SAREVO root listing, md5 of both `SuddenAttackFinal.exe` and both `CShell.dll`; the archive deleted | nobody (evidence) |
| S6 | Set up MSBuild | MSBuild on PATH | S7 |
| S7 | Build `Server.sln` Debug x86 v143 | `source/Server/Built/Debug/GameServer/GameServer.exe` | S13 |
| S8 | Install SQL Server 2022 Express, TCP on 1433 | a listening SQL Server on `127.0.0.1:1433` | S10, S11, S12 |
| S9 | Locate `sqlcmd.exe` | `SQLCMD` | S10, S11 |
| S10 | Create `LOW_DB` and `SALOGDB` and run the repo's scripts | both databases, schema, procedures, seed rows, and the launch-ticket procedures from `003_launch_ticket.sql` and `004_ticket_consume_by_ip.sql` | S11, S12, the server at runtime, the ticket chain in S15 |
| S11 | Seed the server row, account 1, and the ticket account | the `ServerStatus` row for `127.0.0.1:12000`, `user_no` 1 in `MB_USR`, its `GM_CHARACTER` row, and `user_no` 1041 (`pilot@sa.test`) in `SA_USERS` with its `MB_USR` and `GM_CHARACTER` rows | the server at login, the sign-in service in S15 |
| S12 | Verify the ADO connection string the server will use | `DB_CONN`, the first provider that actually opens `LOW_DB` | S13 |
| S13 | Stage the run directory | `C:\sa-run\` with `GameServer.exe`, its DLLs, `libcomservice2.dll`, `Config.ini` (port, database, ten channels, and no `PreAuthUserNo` at all), `Table.ini`, `dbgwin.ps1` | S15 |
| S14 | Build the client helper, and install the sign-in service's dependencies | `C:\sa-run\sa-helper.exe`, then a search that prints where it was found and throws if it was not; `server/login/node_modules` with `mssql`, `express` and `express-rate-limit` | S15 |
| S15 | Run the server, the site and the client together | the whole client result, plus the ticket chain: a probe with no ticket being refused, the ticket the site issued, its consumption, and the `user_no` the login procedure was called with; see S15.1 to S15.7 | S16, S17 |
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
| S15.7 | Print the ticket chain: the probe's refusal, the site's answer, `SA_LAUNCH_TICKET` before and after, the server's own lines, and the `user_no` on the `SP_GS_MB_LOGIN` line | the proof that identity came from a ticket |

## What counts as success

**The identity.** The run passes on one chain, and nothing else counts for it:

1. S15's probe connects with no ticket and is refused with 101 result 12 and the
   text from the server. That is the control: there is no default account.
2. The sign-in service answers `POST /api/launch` for `pilot@sa.test` with a
   ticket, and `SA_LAUNCH_TICKET` holds that ticket against user number 1041 and
   the address the request came from, unconsumed.
3. The real client connects through the helper and gets past 111/112/113, and
   the row in `SA_LAUNCH_TICKET` is consumed, by this server, at the address it
   sees.
4. The `SP_GS_MB_LOGIN` line in `Event.txt` carries `user_no` 1041 - the number
   the ticket carried - while the pipe block carried 1 and `Config.ini` carries
   no account at all.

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
