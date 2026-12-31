#pragma once

// ===========================================================================
//  Service/Achievement.h - the achievement block the revo client reads.
//
//  Read from SAREVO/game/CShell.dll, 3,973,120 bytes,
//  md5 5467eece716992ec2b609c45b88ea035, image base 0x10000000.
//  Every field carries the client address that reads it.
//
//  The client does not receive a list and does not receive ids. Its own
//  table (0x1026d390..0x1026d650, 22 entries of 32 bytes) fixes the order,
//  and these four packets fill the local player's stat arrays by index.
//  The dispatch that maps an achievement to its array is 0x100b8e44.
//
//  Names here are ours; the client never names these packets.
// ===========================================================================

#ifdef _SERVER

	#include "../../../Jolyo/NJean/Application/Packet.h"

#elif _TESTCLIENT

	#include "../../../../SAClient/Network/NJean/Application/Packet.h"

#else

	#include "../../Lib_Network/NJean/Application/Packet.h"

#endif

namespace Packet {			namespace Service {			namespace Achievement {

// The four requests and the four blocks do not form a contiguous run:
// requests are 653, 655, 657, 659 and the blocks are 661..664. The base is
// here only so the numbers are not written twice; each struct states its own
// command as the client's dispatcher sees it.
enum						{ s_nAchievementCode = 653 };

// ---------------------------------------------------------------------------
//  653 CQ_RecordBlock1 - client -> server, 4 bytes, no payload.
//  Built at 0x101516b0, which writes 0x028d at +2 and 4 at +0 and calls the
//  send routine 0x10233280. Sent from screen transitions, e.g. the call at
//  0x100a09b5 inside 0x100a0440.
//  The client does not wait for an answer; it draws whatever is in its
//  arrays. The server answers with 661..664.
// ---------------------------------------------------------------------------
struct CQ_RecordBlock1
:	public					CPacket
{
	enum					{ s_nCode = s_nAchievementCode + 0 };
};

// ---------------------------------------------------------------------------
//  655 CQ_RecordBlock2 - client -> server, 4 bytes. Builder 0x101516f0
//  (0x028f), caller example 0x1001f87a.
// ---------------------------------------------------------------------------
struct CQ_RecordBlock2
:	public					CPacket
{
	enum					{ s_nCode = s_nAchievementCode + 2 };
};

// ---------------------------------------------------------------------------
//  657 CQ_RecordBlock3 - client -> server, 4 bytes. Builder 0x10151250
//  (0x0291).
// ---------------------------------------------------------------------------
struct CQ_RecordBlock3
:	public					CPacket
{
	enum					{ s_nCode = s_nAchievementCode + 4 };
};

// ---------------------------------------------------------------------------
//  659 CQ_RecordBlock4 - client -> server, 4 bytes. Builder 0x10151bf1
//  (0x0293), caller example 0x1008f311 inside 0x1008f260.
// ---------------------------------------------------------------------------
struct CQ_RecordBlock4
:	public					CPacket
{
	enum					{ s_nCode = s_nAchievementCode + 6 };
};

// ---------------------------------------------------------------------------
//  661 SN_WeaponKills - server -> client, 28 bytes.
//  Handler 0x1015620a: six dwords at +4, +8, +0xc, +0x10, +0x14, +0x18,
//  each passed to setter 0x100c6b00 (index 0..5) which writes the local
//  player's +0xc4[index] and turns a negative into 0.
//  The client checks no length and reads exactly six dwords.
//  Order, from the table's ordinals 0..5: assault, sniper, CQ, side arm,
//  melee, grenades.
// ---------------------------------------------------------------------------
struct SN_WeaponKills
:	public					CPacket
{
	enum					{ s_nCode = s_nAchievementCode + 8 };

	int						m_nValue[ 6 ];	// +0x004
};

// ---------------------------------------------------------------------------
//  662 SN_MissionCounts - server -> client, 20 bytes.
//  Handler 0x10156256: four dwords at +4..+0x10, setter 0x100c62c0 writes
//  the local player's +0xdc[index] (index 0..3).
//  Order: combat, intel, field, special mission.
// ---------------------------------------------------------------------------
struct SN_MissionCounts
:	public					CPacket
{
	enum					{ s_nCode = s_nAchievementCode + 9 };

	int						m_nValue[ 4 ];	// +0x004
};

// ---------------------------------------------------------------------------
//  663 SN_ModeWins - server -> client, 28 bytes.
//  Handler 0x101562a2: six dwords at +4..+0x18, setter 0x100c64c0 writes
//  the local player's +0xec[index] (index 0..5).
//  Order: team deathmatch, demolition, occupation, submission, capture,
//  touchdown.
// ---------------------------------------------------------------------------
struct SN_ModeWins
:	public					CPacket
{
	enum					{ s_nCode = s_nAchievementCode + 10 };

	int						m_nValue[ 6 ];	// +0x004
};

// ---------------------------------------------------------------------------
//  664 SN_SocialCounts - server -> client, 24 bytes.
//  Handler 0x101562f2: five dwords at +4..+0x14, setter 0x100c5d20 writes
//  the local player's +0x104[index] (index 0..4).
//  Order: supporting a comrade, clan war count, clan war victory, playing
//  together, room leader.
// ---------------------------------------------------------------------------
struct SN_SocialCounts
:	public					CPacket
{
	enum					{ s_nCode = s_nAchievementCode + 11 };

	int						m_nValue[ 5 ];	// +0x004
};

// 22 achievements in the client's table, 21 slots in these four packets, and
// one (Big Head, id 1) that is the dword at the local player's +0xc0: no
// packet writes it, and the client zeroes it on reset at 0x10151f80, so it is
// deliberately not sent.

} /* Achievement */		} /* Service */		} /* Packet */
