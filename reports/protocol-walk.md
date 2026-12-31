# Protocol walk: login -> channel -> lobby -> room -> ready -> match

One TCP connection to 127.0.0.1:12000 held open across every step, one packet at a time.
Every packet is built from the struct named in its column; the reply column is the raw bytes the server sent.

| # | packet sent (struct, file) | bytes sent | bytes received | server state line | result |
|---|---|---|---|---|---|
| 1 | 1. CQ_Login (100) Login.h | 23 00 64 00 31 32 37 2e 30 2e 30 2e 31 00 00 00 00 00 00 00 00 31 00 00 00 00 00 00 00 00 00 00 00 00 00 10 10 | 0c 00 65 00 00 00 00 00 00 00 00 00 10 10 | Dev	OnPacket : U(0) 100 | WORKS: 101 result 0, player index 0; also 101 |
| 2 | error: Exception calling "Write" with "3" argument(s): "Unable to write data to the transport connection: An existing connection was forcibly closed by the remote host.." | (none) | nothing | (no server line) | ERROR: Exception calling "Write" with "3" argument(s): "Unable to write data to the transport connection: An existing connection was forcibly closed by the remote host.." |

**First step that does not work:** step 2 (error: Exception calling "Write" with "3" argument(s): "Unable to write data to the transport connection: An existing connection was forcibly closed by the remote host.."): ERROR: Exception calling "Write" with "3" argument(s): "Unable to write data to the transport connection: An existing connection was forcibly closed by the remote host.."

Raw log with every Event.txt / stdout.txt / dbg.txt line next to its step: session-probe.txt (same artifact).
