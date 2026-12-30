# Held for match start - not verified, not action

These two findings arrived from an agent whose work on the old repo is being retired. They are
kept here so they are not lost, and they must be re-derived from the deployed binary
(`SAREVO/game/CShell.dll`) before anything is built on them. Nothing in this file is evidence.

## 400 NN_Ready (unverified)

The client sends 12 bytes: an int index at +4 and a bool ready at +8. The old server required
the index to equal the player's server index, and the client does not reliably fill it, so only
one player could ever become ready.

To check on the deployed binary: the command-400 member packet, the send site that fills the
index and the ready flag, and whether the index is the client's own player index or a slot.

## 408 SN_Host (unverified)

This is the packet that moves the client from the room into the match. The client's handler
reads a WORD at +4 and a NUL-terminated address string at +8, logs "MandateHost", then calls
its match-entry path. The old server sent the 2009 empty struct, so the client got port 0 and an
empty address and never entered the match.

Two things worth checking there: the address the server hands out is the host's claimed address
rather than the address the server sees the host on (which would explain why a match only starts
when every player is on one network), and the server refuses a one-player start by design, so
any harness for this flow needs two connections.

To check on the deployed binary: the command-408 handler, the "MandateHost" string's xref, and
what the match-entry path does with the address it is given.
