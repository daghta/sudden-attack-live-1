// ===========================================================================
//  packets/room.h  -  the room flow, written from the deployed client.
//
//  Read from SAREVO/game/CShell.dll, 3,973,120 bytes,
//  md5 5467eece716992ec2b609c45b88ea035, image base 0x10000000.
//  Every field carries the client address that writes or reads it.
//  See flows/03-rooms.md for the full account.
//
//  Field names follow the 2009 server/client source (Share/Packet/Service/
//  Room.h, Share/LogicObject/Room/Option.h) for structure only. Offsets and
//  lengths are the deployed binary's. The command base is 600, confirmed by
//  four independent receive handlers.
//
//  NOT HERE: 600 (room list) and 687 (the packet that asks for it). Both are
//  read by the client but their field meanings are not established yet. Do
//  not invent them.
// ===========================================================================
#pragma once

#pragma pack(push, 1)

// ---------------------------------------------------------------------------
//  RoomOption - the 11-byte blob every room packet carries.
//  Readers and writers are one-line accessors on the blob:
//    +0 & 0x01        0x10007540   team balance       (2009 m_cOption 0x01)
//    +0 >>1 & 0x01    0x10007480   runnable in battle (2009 m_cOption 0x02)
//    +0 >>2 & 0x01    0x10007520   password           (2009 m_cOption 0x04)
//    +0 >>3 & 0x01    0x10007530   playing            (2009 m_cOption 0x08)
//    +1 & 0x0f        0x100074d0   mode, 3 or 5       (2009 m_cModeTeam low)
//    +1 >>4 + 1       0x100074f0   team max, 1..8     (2009 m_cModeTeam high)
//    +2 & 0x0f        0x10007500   time index -> table 0x10259ba8
//    +2 >>4 +1 *20    0x100074b0   kill limit, 20..160
//    +3               0x100074e0   round limit, clamped 1..15
//    +4               0x100074c0   map index
//    +5               0x100074a0   logged as GameModeIndex; writer 0x10007570
//    +6               0x10007510   writer 0x10007560
//    +7 (dword)       0x10007490   writer 0x10007550
//  The 2009 Option is 6 bytes. This one is 11. Bytes +5, +6 and the dword at
//  +7 have no 2009 counterpart and no established meaning.
// ---------------------------------------------------------------------------
struct RoomOption
{
    unsigned char   byFlags;        // 0x0  1  bits 0..3, see above
    unsigned char   byModeTeam;     // 0x1  1  low nibble mode, high nibble team-1
    unsigned char   byTimeKill;     // 0x2  1  low nibble time, high nibble kill-1
    unsigned char   byRound;        // 0x3  1  1..15
    unsigned char   byMap;          // 0x4  1
    unsigned char   byGameMode;     // 0x5  1  written with the mode as well
    unsigned char   byUnknown6;     // 0x6  1
    unsigned int    dwUnknown7;     // 0x7  4
};

// ---------------------------------------------------------------------------
//  610 CQ_Create - client -> server, 70 bytes.
//  Sender 0x1014f7e0, buffer and length from the table entry at 0x101615a5,
//  send at 0x1014f9de. Sent in state 1, or in state 10 when the mode is 5
//  (BOMB) (0x1014f804-0x1014f824).
//  Password copied to +4 (0x1014f8c0), name strcpy_s'd to +0x15 with size
//  0x24 (0x1014f8f1), option written at +0x3a (0x1014f8ab onwards).
//  Field order and sizes are the 2009 CQ_Create exactly: 4 + 17 + 37 + 11 = 69,
//  padded to 70.
// ---------------------------------------------------------------------------
struct CQ_Create
{
    enum { s_nCode = 610 };

    unsigned short  wLength;        // 0x000   2  always 0x46
    unsigned short  wCommand;       // 0x002   2  610
    char            szPass[17];     // 0x004  17  NUL-terminated
    char            szName[37];     // 0x015  37  NUL-terminated
    RoomOption      stOption;       // 0x03a  11
    unsigned char   byPad;          // 0x045   1
};

// ---------------------------------------------------------------------------
//  611 SA_Create - server -> client.
//  Handler 0x10157851, log "[NETWORK] Recv CreateRoom : %d" (0x1027bcac).
//  Accepted in state 1 or 10 (0x1015786c). Non-zero result posts UI 6
//  (0x101578b2). On success: index read at +8 (0x101578be), team at +5
//  (0x101578db), client switches to state 3 (0x101578f4).
//  The 2009 struct is only {result, team}; this build also reads an index.
//  GAP: the client pushes the dword at +8, so it reads 4 bytes there. Whether
//  the wire field is a word or a dword cannot be told from the client.
// ---------------------------------------------------------------------------
struct SA_Create
{
    enum { s_nCode = 611 };

    unsigned short  wLength;        // 0x000  2
    unsigned short  wCommand;       // 0x002  2  611
    unsigned char   byResult;       // 0x004  1  0 = success
    unsigned char   byTeam;         // 0x005  1
    unsigned short  wPad;           // 0x006  2
    unsigned int    dwRoomIndex;    // 0x008  4
};

// ---------------------------------------------------------------------------
//  606 CQ_Join - client -> server, 24 bytes.
//  Sender 0x10150690, sent in state 1 (0x1015069b). Room index stored at +4
//  (0x101506e4), password copied to +6 (0x101506b0-0x101506d1).
//  Matches 2009 CQ_Join (m_nRoomIndex, m_strPass[s_nPass + 1] = 18).
// ---------------------------------------------------------------------------
struct CQ_Join
{
    enum { s_nCode = 606 };

    unsigned short  wLength;        // 0x000  2  always 0x18
    unsigned short  wCommand;       // 0x002  2  606
    unsigned short  wRoomIndex;     // 0x004  2
    char            szPass[18];     // 0x006 18  NUL-terminated
};

// ---------------------------------------------------------------------------
//  607 SA_Join - server -> client.
//  Handler 0x1015eab0, log "[NETWORK] Recv JoinRoom : %d" (0x1027bccc),
//  requires state 1 (0x1015ead6), jump table on the result byte at 0x1015ed04.
//  Success path: user count +8 (0x1015eafe), room index +6 (0x1015eb0e),
//  team +9 (0x1015eb30), state 3 (0x1015eb49), option at +0xa (0x1015eb50).
//  Field order is the 2009 SA_Join exactly.
// ---------------------------------------------------------------------------
struct SA_Join
{
    enum { s_nCode = 607 };

    unsigned short  wLength;        // 0x000  2
    unsigned short  wCommand;       // 0x002  2  607
    unsigned char   byResult;       // 0x004  1  0..7 all dispatched; 0 = success
    unsigned char   byPad;          // 0x005  1
    unsigned short  wRoomIndex;     // 0x006  2
    unsigned char   byUserCount;    // 0x008  1
    unsigned char   byTeam;         // 0x009  1
    RoomOption      stOption;       // 0x00a 11
};

// ---------------------------------------------------------------------------
//  614 NN_ChangeOption - client -> server, relayed to the room, 36 bytes.
//  Buffer from the table entry at 0x10161609. Handler 0x101575b0 calls
//  0x1015d3e0(packet, 0), which requires state 3 (0x1015d485) and reads the
//  room index dword at +4 (0x1015d477) and the option at +8 (0x1015d400).
//  GAP: 4 + 4 + 11 = 19, so 17 bytes at +0x13 are sent and read by nothing in
//  the client. 17 is s_nPass. A password is the obvious guess and is not
//  evidence; do not fill it from this file.
// ---------------------------------------------------------------------------
struct NN_ChangeOption
{
    enum { s_nCode = 614 };

    unsigned short  wLength;        // 0x000   2  always 0x24
    unsigned short  wCommand;       // 0x002   2  614
    unsigned int    dwRoomIndex;    // 0x004   4
    RoomOption      stOption;       // 0x008  11
    unsigned char   byUnknown[17];  // 0x013  17  sent, never read
};

// ---------------------------------------------------------------------------
//  615 SN_ChangeOption - server -> client, same shape as 614.
//  Handler 0x101575bd calls 0x1015d3e0(packet, 1), which requires state 1
//  (0x1015d3f3) and reads the room index at +4 and the option at +8.
// ---------------------------------------------------------------------------
struct SN_ChangeOption
{
    enum { s_nCode = 615 };

    unsigned short  wLength;        // 0x000   2
    unsigned short  wCommand;       // 0x002   2  615
    unsigned int    dwRoomIndex;    // 0x004   4
    RoomOption      stOption;       // 0x008  11
};

// ---------------------------------------------------------------------------
//  616 SN_ChangeOptionFail - server -> client.
//  Handler 0x101575ca. Requires state 3; when the client's mode field at
//  [obj+0x3010] is 5 it shows "Could not save the bot room settings."
//  (0x1027b138). 2009 result values: 1 FAIL_TEAMMAX, 2 FAIL_MODE.
// ---------------------------------------------------------------------------
struct SN_ChangeOptionFail
{
    enum { s_nCode = 616 };

    unsigned short  wLength;    // 0x000  2
    unsigned short  wCommand;   // 0x002  2  616
    unsigned char   byResult;   // 0x004  1
};

#pragma pack(pop)
