// ===========================================================================
//  packets/channel.h  -  the channel and lobby flow, written from the
//  deployed client.
//
//  Read from SAREVO/game/CShell.dll, 3,973,120 bytes,
//  md5 5467eece716992ec2b609c45b88ea035, image base 0x10000000.
//  Every field carries the client address that writes or reads it.
//  See flows/02-channels.md for the full account.
//
//  Field names follow the 2009 client source (Lib_Packet/Service/Channel.h)
//  for structure only. Offsets, lengths and command numbers are the deployed
//  binary's; where the two disagree the binary wins, and the two places they
//  disagree are marked below.
// ===========================================================================
#pragma once

#pragma pack(push, 1)

// ---------------------------------------------------------------------------
//  573 CS_EnterChannel - client -> server, 4 bytes, no payload.
//  Buffer built by the packet table at 0x1016191a, sent at 0x1014fbc0 with
//  the log string "[NETWORK] Send Enter Channel" (0x1027b294). No state check.
//  Not in the 2009 source. No receive handler in the client.
// ---------------------------------------------------------------------------
struct CS_EnterChannel
{
    enum { s_nCode = 573 };

    unsigned short  wLength;    // 0x000  2  always 4
    unsigned short  wCommand;   // 0x002  2  573
};

// ---------------------------------------------------------------------------
//  200 SN_Info - server -> client, the number of channels that follow.
//  Handler 0x1015581f, dispatched from 0x10155510 (case 200). It clears the
//  room list (0x10066080), sets screen state 6 (0x10114a80 at 0x10155834),
//  then reads the count at +4 (0x10155839). The count is clamped before use:
//  capped at 2 in normal mode (0x1015587b-0x10155889), and reduced by 2 in
//  WAR mode (0x10155855-0x10155870).
// ---------------------------------------------------------------------------
struct SN_Info
{
    enum { s_nCode = 200 };

    unsigned short  wLength;        // 0x000  2
    unsigned short  wCommand;       // 0x002  2  200
    unsigned char   byChannelCount; // 0x004  1  see the clamp above
};

// ---------------------------------------------------------------------------
//  201 SN_Enter - server -> client, one channel. Send one per channel, after
//  200, in index order.
//  Handler 0x10155894. Requires screen state 6 (0x10155899) or the packet is
//  dropped. Index at +4 (0x101558a2); entries with index >= 2 are dropped in
//  normal mode (0x101558d4) and entries with index < 2 in WAR mode
//  (0x101558c5). Max at +6 and current at +8 (0x1015595f, 0x1015596a).
//
//  DIFFERS FROM 2009: the 2009 struct has no name. The deployed client reads a
//  NUL-terminated name at +0xa (0x101558da) and formats it into a 64-byte
//  buffer (0x100109d0, "%s", size 0x40), so it displays at most 63 characters.
//  The client checks no packet length.
//
//  GAP: szName[32] is our choice. The client does not state a field length.
// ---------------------------------------------------------------------------
struct SN_Enter
{
    enum { s_nCode = 201 };

    unsigned short  wLength;        // 0x000   2
    unsigned short  wCommand;       // 0x002   2  201
    unsigned char   byIndex;        // 0x004   1  0 or 1 on a normal server
    unsigned char   byPad;          // 0x005   1  never read by the client
    unsigned short  wMaxUser;       // 0x006   2  read as signed short
    unsigned short  wCurrentUser;   // 0x008   2  read as signed short
    char            szName[32];     // 0x00a  32  NUL-terminated; our length
};

// ---------------------------------------------------------------------------
//  202 CQ_Join - client -> server, 6 bytes.
//  Sender 0x10150620, log "[NETWORK] Send JoinChannel" (0x1027b1a0), sent
//  only in screen state 6 (0x1015062b). The index argument is stored at +4
//  (0x10150661); +5 is never written.
// ---------------------------------------------------------------------------
struct CQ_Join
{
    enum { s_nCode = 202 };

    unsigned short  wLength;        // 0x000  2  always 6
    unsigned short  wCommand;       // 0x002  2  202
    unsigned char   byChannelIndex; // 0x004  1
    unsigned char   byPad;          // 0x005  1  uninitialised
};

// ---------------------------------------------------------------------------
//  203 SA_Join - server -> client.
//  Handler 0x1015e820 (via 0x10155a6d). Log "[NETWORK] Recv JoinChannel: %d"
//  (0x1027bbf8). Result at +4 (0x1015e83d): 1 posts UI 0xb7 (0x1015e8bb),
//  2 posts UI 0xb8 (0x1015e883), 0 stores +6 into this+0x1298 (0x1015e958)
//  and +8 into this+0x1294 (0x1015e962) and then sends 687.
//  Result values match the 2009 E_RESULT: SUCCESS, WRONG_INDEX, FULL.
// ---------------------------------------------------------------------------
struct SA_Join
{
    enum { s_nCode = 203 };

    enum E_RESULT
    {
        SUCCESS         = 0,
        WRONG_INDEX     = 1,
        FULL            = 2,
    };

    unsigned short  wLength;        // 0x000  2
    unsigned short  wCommand;       // 0x002  2  203
    unsigned char   byResult;       // 0x004  1  E_RESULT
    unsigned char   byPad;          // 0x005  1  never read
    short           nRoomCount;     // 0x006  2  only read on SUCCESS
    short           nUserCount;     // 0x008  2  only read on SUCCESS
};

// ---------------------------------------------------------------------------
//  687 - client -> server, 52 bytes. One chunk of a buffer transfer, NOT the
//  room-list request. This struct was called CQ_RoomListRequest until the
//  rooms flow read the receive path; the name was wrong and has been changed.
//  Built on the stack in the 203 success path at 0x1015e8f9 and sent at
//  0x1015e92f. +4 is zeroed (0x1015e907), +8 is the byte 6 (0x1015e903), +9
//  is a 41-byte string field filled with "" (strcpy_s size 0x29, 0x1015e900).
//  Not in the 2009 source.
//  The same command received is a 244-byte chunk: handler 0x10159037 calls
//  0x1015f6c0, which for 687 (0x2af) requires length 0xf4, an id at +4 that
//  must equal the buffer id opened by a 685, the total size at +8, the offset
//  at +0xc and a chunk of up to 224 bytes at +0x10. What this 52-byte send
//  means inside that exchange, and whether the room list travels this way, is
//  not established - see flows/03-rooms.md.
// ---------------------------------------------------------------------------
struct CQ_BufferChunk          // name is ours; the client never names it
{
    enum { s_nCode = 687 };

    unsigned short  wLength;    // 0x000   2  always 0x34
    unsigned short  wCommand;   // 0x002   2  687
    unsigned int    dwZero;     // 0x004   4  always 0
    unsigned char   byType;     // 0x008   1  always 6 in the one send observed
    char            szName[41]; // 0x009  41  empty in the one send observed
};

// ---------------------------------------------------------------------------
//  204 CN_Away - client -> server, 4 bytes, no payload.
//  Sender 0x1014ed30, sent in screen state 1 (0x1014ed38). The caller at
//  0x1008e2bc clears the room list right after sending (0x10066080), so the
//  client expects the channel list again in answer.
// ---------------------------------------------------------------------------
struct CN_Away
{
    enum { s_nCode = 204 };

    unsigned short  wLength;    // 0x000  2  always 4
    unsigned short  wCommand;   // 0x002  2  204
};

// ---------------------------------------------------------------------------
//  205 CN_Refresh - client -> server, 4 bytes, no payload.
//  Sender 0x10151050, sent in screen state 6 (0x10151058).
// ---------------------------------------------------------------------------
struct CN_Refresh
{
    enum { s_nCode = 205 };

    unsigned short  wLength;    // 0x000  2  always 4
    unsigned short  wCommand;   // 0x002  2  205
};

// ---------------------------------------------------------------------------
//  206 CQ_QuickJoin - client -> server, 6 bytes.
//  Sender 0x1014f340, sent in screen state 1 (0x1014f34b). The index argument
//  is stored at +4 (0x1014f369); a second dword argument is kept client-side
//  at this+0x12c0 (0x1014f360) and is never sent.
// ---------------------------------------------------------------------------
struct CQ_QuickJoin
{
    enum { s_nCode = 206 };

    unsigned short  wLength;        // 0x000  2  always 6
    unsigned short  wCommand;       // 0x002  2  206
    unsigned char   byChannelIndex; // 0x004  1
    unsigned char   byPad;          // 0x005  1  uninitialised
};

// ---------------------------------------------------------------------------
//  207 SA_QuickJoin - server -> client.
//  Handler 0x10155982, log "[NETWORK] Recv ChannelQuickJoin" (0x1027bc3c).
//  Only the result byte at +4 is read (0x10155992): 0 -> 0x1008ca20
//  (0x101559f8), 1 -> this+0x12c0 = -1 and 0x100fe720(1) (0x101559cb),
//  2 -> this+0x12c0 = -1 and UI 0xb8 (0x101559a8).
//
//  DIFFERS FROM 2009: the 2009 struct also carries a channel index and room
//  and user counts. The deployed client reads none of them; they are dropped
//  here. A server that sends them anyway is not read.
// ---------------------------------------------------------------------------
struct SA_QuickJoin
{
    enum { s_nCode = 207 };

    enum E_RESULT
    {
        SUCCESS             = 0,
        FAIL_WRONG_CHANNEL  = 1,
        FAIL_CHANNEL_FULL   = 2,
    };

    unsigned short  wLength;    // 0x000  2
    unsigned short  wCommand;   // 0x002  2  207
    unsigned char   byResult;   // 0x004  1  E_RESULT
};

// ---------------------------------------------------------------------------
//  574 CS_ExitChannel - client -> server, 4 bytes, no payload.
//  Buffer built by the packet table at 0x10161906, sent at 0x1014fdd0 with
//  the log string "[NETWORK] Send Exit Channel" (0x1027b2b4). No state check.
//  Not in the 2009 source. No receive handler in the client, so nothing is
//  required in answer.
// ---------------------------------------------------------------------------
struct CS_ExitChannel
{
    enum { s_nCode = 574 };

    unsigned short  wLength;    // 0x000  2  always 4
    unsigned short  wCommand;   // 0x002  2  574
};

#pragma pack(pop)
