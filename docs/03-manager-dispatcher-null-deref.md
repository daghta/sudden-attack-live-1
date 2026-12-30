# An unfixed null dereference in the manager dispatcher

**Status: found on 2026-12-30, not fixed.** Recorded here so it is a known
decision, not an accident waiting to happen again.

## What it is

`source/Server/GameServer/Manager/Provider.cpp`, `Provider::OnPacket`, lines 43-53
in this tree:

```cpp
void
Provider::OnPacket( PACKET * i_pPacket )
{
    IProcess * pProcess		= IProcess::ICONTAINER()->Search( i_pPacket->GetCommand() );
    if( pProcess == NULL )
    {
        IClient::ISESSION()->Close( this );
    }

    CBOOL bResult			= pProcess->Execute( this, i_pPacket );

    if( bResult == FALSE )
    {
        IClient::ISESSION()->Close( this );
    }
}
```

There is no `return` after the NULL check. When a packet reaches the manager
layer and no process is registered for its command, the code closes the
connection and then calls a virtual method through a null pointer.

## What it looks like when it happens

The process dies with `0xC0000005` (access violation) a few milliseconds after
the packet arrives, and the connection closes because the process is gone. There
is no message anywhere: `ICONSOLE()->Write` is not what reaches `dbg.txt`, so the
log is silent and the only evidence is the exit code.

That is exactly what happened in run 52827409827: the server accepted the revo
client's command 111, `Search(111)` returned NULL, and GameServer exited with
-1073741819.

## Why it has not bitten the server before

A connection only reaches this code if `Manager::Builder::Build` accepts its
first packet, and that builder accepts exactly one command, 100. Every other
first packet is refused earlier, in `Dispatcher/Handler/Provider.cpp`, where a
null client is handled correctly (`CloseRequest` and return). The null call is
only reachable when a new command is added to that builder - which is what we
did, and then undid.

## Why it is not fixed here

Fixing it is a one-line change (`return;` after the close) but it changes the
behaviour of every unrecognised command at the manager layer, and that is a
decision of its own. It should not ride along with the login handshake. The
handshake now avoids the path entirely: the revo client's 111 is accepted by
`Player::Builder`, so the connection belongs to the login state machine and the
manager dispatcher is never entered.

## When it will matter

Any future work that registers a new command in `Manager::Builder::Build`, or
that sends an unregistered command to an established manager session. At that
point the one-line fix above is the right change, on its own.
