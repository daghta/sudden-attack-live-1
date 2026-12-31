// ===========================================================================
//  source/Server/Share/Packet/Service/Clan.h  -  the clan family, written
//  from the deployed client.
//
//  Read from SAREVO/game/CShell.dll, 3,973,120 bytes,
//  md5 5467eece716992ec2b609c45b88ea035, built 2026-12-17, image base
//  0x10000000. Every field below carries the client address that writes it on
//  the way out or reads it on the way in. flows/04-clan.md has the same table
//  in documentation form, with the builder address for each command, and the
//  sequence the client follows.
//
//  The clan family in this client is NOT the 544-599 range the earlier reading
//  assumed. 544 is sent only from screen 3, 568 is training mode, 573 and 574
//  are channel enter and exit, and 548/551/553/557/561/564/566/576/578/581/
//  582/590/592/599 are room and match packets. The clan commands are the ones
//  in this file.
//
//  Sizes are the client's own: each is the length the client writes into the
//  packet it builds, from the client's packet table
//  (packets/client-packet-table.csv), so sizeof( struct ) must equal it.
// ===========================================================================
#pragma once

#ifdef _SERVER

	#include "../../../Jolyo/NJean/Application/Packet.h"

#elif _TESTCLIENT

	#include "../../../../SAClient/Network/NJean/Application/Packet.h"

#else

	#include "../../Lib_Network/NJean/Application/Packet.h"

#endif

namespace Packet {			namespace Service {			namespace Clan {

#pragma pack(push, 1)

// ---------------------------------------------------------------------------
//  519 CQ_CreateClan - client -> server, 26 bytes.
//  Built by 0x1014f760, reached from the create-clan popup's confirm callback
//  (0x1001df70) after the dialog at 0x1001e200 asks "Creating a clan will cost
//  10,000 points. Do you want to proceed?" (0x1025c030).
//  The name is copied to +4 and terminated at +0x18 (0x1014f77b-0x1014f7b0),
//  at most 21 characters.
// ---------------------------------------------------------------------------
struct CQ_CreateClan
: public CPacket
{
	enum					{ s_nCode = 519 };

	char					m_szName[22];		// 0x04  22  NUL-terminated
};

// ---------------------------------------------------------------------------
//  526 CQ_ClanInvite - client -> server, 108 bytes.
//  Built by 0x1014f490 ("[NETWORK] Sending Clan Invite: master='%s',
//  invitee='%s', clan='%s'", 0x1027dfd8); the three strings are filled by
//  0x101613d0, which writes arg1 at +4, arg2 at +0x2d and arg3 at +0x56.
//  Each copy loop is bounded at 0x28 characters except the last, which the
//  packet's own 108-byte length cuts at 21.
// ---------------------------------------------------------------------------
struct CQ_ClanInvite
: public CPacket
{
	enum					{ s_nCode = 526 };

	char					m_szMaster[41];		// 0x04  41  inviter's nick
	char					m_szInvitee[41];	// 0x2d  41  invited nick
	char					m_szClan[22];		// 0x56  22  clan name
};

// ---------------------------------------------------------------------------
//  539 CQ_EnterClanPage - client -> server, 4 bytes, no payload.
//  Built by 0x1014fc00 ("[NETWORK] Entering Clan Page", 0x1027b1bc), called
//  from the Clan button case in CScreenMain's click dispatcher at 0x1008dc0a.
//  This is the only way the client opens the clan page.
// ---------------------------------------------------------------------------
struct CQ_EnterClanPage
: public CPacket
{
	enum					{ s_nCode = 539 };
};

// ---------------------------------------------------------------------------
//  542 CQ_ExitClanPage - client -> server, 4 bytes, no payload.
//  Built by 0x1014fe10 and 0x10150540 ("[NETWORK] Send Exit Clan",
//  0x1027b278); both are gated on the client being on screen 7.
// ---------------------------------------------------------------------------
struct CQ_ExitClanPage
: public CPacket
{
	enum					{ s_nCode = 542 };
};

// ---------------------------------------------------------------------------
//  546 CQ_ClanAccept - client -> server, 88 bytes.
//  Built by 0x10152290 ("[NETWORK] Sending Clan Invite Accept for clan: %s",
//  0x1027df48) when the invitee accepts; the clan name is copied to +5 and
//  terminated at +5+strlen (0x101522dd-0x10152319). +4 is written by nobody:
//  it is whatever the member held before, so the server must not read it.
// ---------------------------------------------------------------------------
struct CQ_ClanAccept
: public CPacket
{
	enum					{ s_nCode = 546 };

	unsigned char			m_byUnused;			// 0x04  1   not written by the client
	char					m_szClan[83];		// 0x05  83  NUL-terminated
};

// ---------------------------------------------------------------------------
//  547 CQ_ClanLeave - client -> server, 46 bytes.
//  Built by 0x1014f5e0 ("[NETWORK] Sending Clan Leave for clan: %s",
//  0x1027e0f0); the clan name is copied to +4 and terminated at +4+strlen
//  (0x1014f60f-0x1014f64a), at most 21 characters.
// ---------------------------------------------------------------------------
struct CQ_ClanLeave
: public CPacket
{
	enum					{ s_nCode = 547 };

	char					m_szClan[42];		// 0x04  42  NUL-terminated
};

// ---------------------------------------------------------------------------
//  571 CQ_ExitClanPageFromLobby - client -> server, 4 bytes, no payload.
//  Built by 0x1014ffd0, the same "[NETWORK] Send Exit Clan" string, gated on
//  the client being on screen 10 instead of 7.
// ---------------------------------------------------------------------------
struct CQ_ExitClanPageFromLobby
: public CPacket
{
	enum					{ s_nCode = 571 };
};

// ---------------------------------------------------------------------------
//  584 CQ_ClanSearch - client -> server, 26 bytes.
//  Built by 0x10151290 ("[NETWORK] Send CS_SearchClan -> '%s'", 0x1027be58).
//  The name is copied to +4, at most 21 characters, and the client then writes
//  its own length word as 6 + strlen (0x101512e1-0x101512e8), so the length
//  varies with the name inside a 26-byte member.
// ---------------------------------------------------------------------------
struct CQ_ClanSearch
: public CPacket
{
	enum					{ s_nCode = 584 };

	char					m_szName[22];		// 0x04  22  NUL-terminated
};

// ---------------------------------------------------------------------------
//  594 CQ_ClanEffect - client -> server, 8 bytes.
//  Built by 0x101514b0 ("[NETWORK] Send SetClanEffect: %d", 0x1027b858);
//  the effect id is written at +4 (0x101514ce).
// ---------------------------------------------------------------------------
struct CQ_ClanEffect
: public CPacket
{
	enum					{ s_nCode = 594 };

	unsigned int			m_dwEffect;			// 0x04  4
};

// ---------------------------------------------------------------------------
//  644 CQ_ClanKick - client -> server, 46 bytes.
//  Built by 0x1014f560 ("[NETWORK] Sending Clan Kick for: %s", 0x1027c790);
//  the target's nick is copied to +4 (0x1014f5a0-0x1014f5a3), at most 41
//  characters, and terminated at +0x2c (0x1014f5b4).
// ---------------------------------------------------------------------------
struct CQ_ClanKick
: public CPacket
{
	enum					{ s_nCode = 644 };

	char					m_szNick[42];		// 0x04  42  NUL-terminated
};

// ---------------------------------------------------------------------------
//  647 CQ_ClanMemberList - client -> server, 4 bytes, no payload.
//  Built by 0x1014f680 ("[NETWORK] Requesting clan member list",
//  0x1027b1dc). This is the client asking for 540 and the 541 rows.
// ---------------------------------------------------------------------------
struct CQ_ClanMemberList
: public CPacket
{
	enum					{ s_nCode = 647 };
};

// ---------------------------------------------------------------------------
//  648 CQ_ClanMark - client -> server, 20 bytes.
//  Built by 0x1014f010 ("[NETWORK] CS_ChangeClanMark - Back:%d/%d
//  Emblem:%d/%d", 0x1027c70c); the four arguments are written at +4, +8, +0xc
//  and +0x10 in the order the log prints them (0x1014f042-0x1014f05b).
// ---------------------------------------------------------------------------
struct CQ_ClanMark
: public CPacket
{
	enum					{ s_nCode = 648 };

	unsigned int			m_dwBack;			// 0x04  4
	unsigned int			m_dwBackId;			// 0x08  4
	unsigned int			m_dwEmblem;			// 0x0c  4
	unsigned int			m_dwEmblemId;		// 0x10  4
};

// ---------------------------------------------------------------------------
//  672 CQ_ClanNameChange - client -> server, 26 bytes.
//  Built by 0x1014f090 ("[NETWORK] CS_ChangeClanName - Clan(%s)",
//  0x1027c768); the name is copied to +4, at most 21 characters, and the
//  length word is written as 6 + strlen (0x1014f0d1-0x1014f0d8).
// ---------------------------------------------------------------------------
struct CQ_ClanNameChange
: public CPacket
{
	enum					{ s_nCode = 672 };

	char					m_szName[22];		// 0x04  22  NUL-terminated
};

// ===========================================================================
//  Server -> client
// ===========================================================================

// ---------------------------------------------------------------------------
//  520 SN_ClanCreateResult - server -> client, 109 bytes.
//  Handler 0x1015a20e. Result byte at +4 (0x1015a214). Result 0 logs
//  "[CLAN] Clan name received: %s" and then shows "Congratulations! Clan '%s'
//  has been created successfully!" from the name at +0x44 (0x1015a24c); result
//  2 shows the same dialog without the log; any other value does nothing at
//  all, so a refusal is silent on this client.
// ---------------------------------------------------------------------------
struct SN_ClanCreateResult
: public CPacket
{
	enum					{ s_nCode = 520 };

	unsigned char			m_byResult;			// 0x04  1   0 = created
	unsigned char			m_byPad[63];		// 0x05  63  never read
	char					m_szClan[41];		// 0x44  41  NUL-terminated
};

// ---------------------------------------------------------------------------
//  539 SN_EnterClanPage - server -> client, 4 bytes, no payload.
//  Handler 0x10156f83: nothing but GotoScreen( 7 ). Answering the client's 539
//  with this is what puts the clan screen on the display.
// ---------------------------------------------------------------------------
struct SN_EnterClanPage
: public CPacket
{
	enum					{ s_nCode = 539 };
};

// ---------------------------------------------------------------------------
//  540 SN_ClanInfo - server -> client, 324 bytes.
//  Handler 0x10156e2f ("[NETWORK] Recv ClanInfo", 0x1027bd7c). The client logs
//  and passes to the screen setter 0x100a5150:
//    +0x2d  owner name   (0x10156e44, "ClanOwner: %s")
//    +0x56  message      (0x10156e5e, "Msg: %s")
//    +0x120 member count (0x10156ecf, "Members: %d")
//    +0x124 wins         (0x10156e94, "Win: %d")
//    +0x128 losses       (0x10156eb0, "Lose: %d")
//    +0x12c owner grade  (0x10156e78, "OwnerGrade: %d")
//    +0x130 emblem back  (0x10156eeb, "EmblemBack: %d")
//    +0x138 emblem       (0x10156f07, "Emblem: %d")
//    +0x13c emblem back id (0x10156f23, "EmblemBackId: %d")
//    +0x140 emblem id    (0x10156f3f, "EmblemId: %d")
//  The clan name itself is never logged; it is at +4, and the three string
//  fields are laid out 41 + 41 + 202 so that the first count lands on 0x120.
//  +0x134 is not read by the client.
// ---------------------------------------------------------------------------
struct SN_ClanInfo
: public CPacket
{
	enum					{ s_nCode = 540 };

	char					m_szClan[41];		// 0x004  41  NUL-terminated
	char					m_szOwner[41];		// 0x02d  41  NUL-terminated
	char					m_szMsg[202];		// 0x056 202  NUL-terminated
	unsigned int			m_dwMembers;		// 0x120   4
	unsigned int			m_dwWin;			// 0x124   4
	unsigned int			m_dwLose;			// 0x128   4
	unsigned int			m_dwOwnerGrade;		// 0x12c   4
	unsigned int			m_dwEmblemBack;		// 0x130   4
	unsigned int			m_dwUnused;			// 0x134   4   never read
	unsigned int			m_dwEmblem;			// 0x138   4
	unsigned int			m_dwEmblemBackId;	// 0x13c   4
	unsigned int			m_dwEmblemId;		// 0x140   4
};

// ---------------------------------------------------------------------------
//  541 SN_ClanMember - server -> client, 68 bytes, one per member, after 540.
//  Handler 0x1015f4d0 ("[NETWORK] Receive Member: %s", 0x1027cf70). The nick at
//  +4 is copied into a 63-byte buffer (0x1015f553), then +0x30, +0x34, +0x38
//  and +0x3c are read as dwords and +0x40 as a byte (0x1015f53e-0x1015f574).
//  The client's member list columns are rank, grade, nick, connection and
//  record, so those three dwords are grade and the two record figures; their
//  exact order is not visible in the client, and this server fills them as
//  grade, wins, losses.
// ---------------------------------------------------------------------------
struct SN_ClanMember
: public CPacket
{
	enum					{ s_nCode = 541 };

	char					m_szNick[44];		// 0x04  44  NUL-terminated
	unsigned int			m_dwGrade;			// 0x30   4
	unsigned int			m_dwWin;			// 0x34   4
	unsigned int			m_dwLose;			// 0x38   4
	unsigned int			m_dwIndex;			// 0x3c   4
	unsigned char			m_byConnected;		// 0x40   1
	unsigned char			m_byPad[3];			// 0x41   3
};

// ---------------------------------------------------------------------------
//  542 SN_ExitClanPage - server -> client, 4 bytes, no payload.
//  Handler 0x10156ceb: if the client is on screen 7, GotoScreen( 1 ). The
//  client sends 542 when the player leaves the page and needs this back to
//  actually return to the room list.
// ---------------------------------------------------------------------------
struct SN_ExitClanPage
: public CPacket
{
	enum					{ s_nCode = 542 };
};

// ---------------------------------------------------------------------------
//  545 SN_ClanInviteNotice - server -> client, 88 bytes.
//  Handler 0x101563af. The client first checks the length word is 0x58
//  (0x101563af), then reads the result at +4 (0x101563dd) and the clan name at
//  +5 (0x101563bb); result 0 opens the invitation dialog with the clan name
//  and the inviter at +0x2e ("[CLAN] Showing invitation dialog for clan: %s
//  from %s", 0x1027de74). Any other result is logged as a failure.
// ---------------------------------------------------------------------------
struct SN_ClanInviteNotice
: public CPacket
{
	enum					{ s_nCode = 545 };

	unsigned char			m_byResult;			// 0x04   1   0 = invitation
	char					m_szClan[41];		// 0x05  41  NUL-terminated
	char					m_szInviter[41];	// 0x2e  41  NUL-terminated
	unsigned char			m_byPad;			// 0x57   1
};

// ---------------------------------------------------------------------------
//  552 SN_ClanMemberJoined - server -> client, 45 bytes.
//  Handler 0x10156766 formats "%s has joined the clan" from the nick at +4
//  (0x10156766) and posts it to the chat of whichever screen is open.
// ---------------------------------------------------------------------------
struct SN_ClanMemberJoined
: public CPacket
{
	enum					{ s_nCode = 552 };

	char					m_szNick[41];		// 0x04  41  NUL-terminated
};

// ---------------------------------------------------------------------------
//  646 SN_ClanLeaveResult - server -> client, 8 bytes.
//  Handler 0x10157550 calls 0x1015d890, which reads the result at +4: 0 means
//  the player left, 1 shows "You are not a member of any clan.", anything else
//  shows "Failed to leave the clan. Please try again." On 0 it reads +5 as the
//  disbanded flag and shows either "You were the last member, so the clan has
//  been disbanded." or "You have left the clan." (0x1015d8a2-0x1015da17).
// ---------------------------------------------------------------------------
struct SN_ClanLeaveResult
: public CPacket
{
	enum					{ s_nCode = 646 };

	unsigned char			m_byResult;			// 0x04  1   0 = left, 1 = not in a clan
	unsigned char			m_byDisbanded;		// 0x05  1
	unsigned char			m_byPad[2];			// 0x06  2
};

// ---------------------------------------------------------------------------
//  571 SN_ExitClanPageFromLobby - server -> client, 4 bytes, no payload.
//  Handler 0x10156d0b: if the client is on screen 10, GotoScreen( 1 ).
// ---------------------------------------------------------------------------
struct SN_ExitClanPageFromLobby
: public CPacket
{
	enum					{ s_nCode = 571 };
};

// ---------------------------------------------------------------------------
//  595 SN_ClanEffectResult - server -> client, 12 bytes.
//  Handler 0x10155aa1 reads the result at +4 and the effect id at +8
//  (0x10155aa7) and shows "Clan Effect #%d has been applied to your account!"
//  or "Failed to apply Clan Effect. Please try again.".
// ---------------------------------------------------------------------------
struct SN_ClanEffectResult
: public CPacket
{
	enum					{ s_nCode = 595 };

	unsigned char			m_byResult;			// 0x04  1
	unsigned char			m_byPad[3];			// 0x05  3
	unsigned int			m_dwEffect;			// 0x08  4
};

// ---------------------------------------------------------------------------
//  585 SN_ClanSearchResult - server -> client, 86 bytes.
//  Handler 0x10156823. The result byte at +4 (0x10156829): 0 shows the found
//  clan, 1 shows "Clan not found.", anything else "Error searching for clan.".
//  On 0 it calls 0x10091090 with the clan name at +0x2c, then the dwords at +8,
//  +0xc, +0x10, then the master nick at +0x41, then the dwords at +0x14, +0x18,
//  +0x1c, +0x20, +0x24 and +0x28 (0x101568a4-0x101568c7). Which of those dwords
//  is the member count and which the record is not visible in the client; this
//  server fills +0xc as the member count and +0x10 and +0x14 as wins and losses.
// ---------------------------------------------------------------------------
struct SN_ClanSearchResult
: public CPacket
{
	enum					{ s_nCode = 585 };

	unsigned char			m_byResult;			// 0x04  1   0 found, 1 not found
	unsigned char			m_byPad[3];			// 0x05  3
	unsigned int			m_dwClanNo;			// 0x08  4
	unsigned int			m_dwMembers;		// 0x0c  4
	unsigned int			m_dwWin;			// 0x10  4
	unsigned int			m_dwLose;			// 0x14  4
	unsigned int			m_dwUnused1;		// 0x18  4   read, never named
	unsigned int			m_dwUnused2;		// 0x1c  4
	unsigned int			m_dwUnused3;		// 0x20  4
	unsigned int			m_dwUnused4;		// 0x24  4
	unsigned int			m_dwUnused5;		// 0x28  4
	char					m_szClan[21];		// 0x2c 21  NUL-terminated
	char					m_szMaster[21];		// 0x41 21  NUL-terminated
};

// ---------------------------------------------------------------------------
//  645 SN_ClanKickResult - server -> client, 53 bytes.
//  Handler 0x101566d0 calls 0x1015d530. Two paths:
//    +5 == 1 : the reader is the one kicked. It logs "[CLAN] You have been
//              kicked from the clan" (0x1027c7b4) and shows "You have been
//              kicked out of the clan." (0x1027c7e0); the nick at +0xc is used
//              to leave the clan's chat.
//    +5 != 1 : the reader did the kicking, and the result byte at +4 picks the
//              message from the switch at 0x1015d870 (0x1015d7a7-0x1015d7b4):
//              0 "[%s] has been kicked out of the clan." (nick at +0xc)
//              1 "You are not a member of any clan."
//              2 "Member not found."
//              3 "This player is not in your clan."
//              4 "You do not have permission to kick this member."
//              5 "You cannot kick yourself."
//              6 and above "Failed to kick the member. Please try again."
// ---------------------------------------------------------------------------
struct SN_ClanKickResult
: public CPacket
{
	enum					{ s_nCode = 645 };

	unsigned char			m_byResult;			// 0x04  1   see the table above
	unsigned char			m_byKicked;			// 0x05  1   1 = the reader was kicked
	unsigned char			m_byPad[6];			// 0x06  6
	char					m_szNick[41];		// 0x0c 41  NUL-terminated
};

// ---------------------------------------------------------------------------
//  649 SN_ClanMarkResult - server -> client, 24 bytes.
//  Handler 0x10157dc1 calls 0x1015cf50, which logs
//  "[NETWORK] Recv ChangeClanMark - Result(%d) Back(%d/%d) Emblem(%d/%d)"
//  (0x1015cf83) and switches on the result byte at +4 against a four-entry
//  table (0x1015cf93-0x1015cf9c, table 0x1015d12c). The four numbers are the
//  dwords at +8, +0xc, +0x10 and +0x14, in the order the log prints them
//  (0x1015cf72-0x1015cf7f).
// ---------------------------------------------------------------------------
struct SN_ClanMarkResult
: public CPacket
{
	enum					{ s_nCode = 649 };

	unsigned char			m_byResult;			// 0x04  1   0 = applied
	unsigned char			m_byPad[3];			// 0x05  3
	unsigned int			m_dwBack;			// 0x08  4
	unsigned int			m_dwBackId;			// 0x0c  4
	unsigned int			m_dwEmblem;			// 0x10  4
	unsigned int			m_dwEmblemId;		// 0x14  4
};

// ---------------------------------------------------------------------------
//  673 SN_ClanNameResult - server -> client, 46 bytes.
//  Handler 0x10157dd7 logs "[NETWORK] Recv ChangeClanName - Result(%d)
//  Clan(%s)" (0x10157de8) with the result byte at +4 and the new name at +5,
//  then switches on the result against a seven-entry table (0x10157df8-0x10157e01,
//  table 0x1015adf0). Result 0 shows "Success! Your clan name has been changed
//  to [%s]." (0x10157e41); the other results show "You do not have a Change
//  Clan Name item.", "You must be in a clan to change the clan name." or
//  "Only the clan owner can change the clan name." in an order this server has
//  not pinned down, so it only sends this packet on success.
// ---------------------------------------------------------------------------
struct SN_ClanNameResult
: public CPacket
{
	enum					{ s_nCode = 673 };

	unsigned char			m_byResult;			// 0x04  1   0 = changed
	char					m_szClan[41];		// 0x05 41  NUL-terminated
};

#pragma pack(pop)

} /* Clan */				} /* Service */				} /* Packet */
