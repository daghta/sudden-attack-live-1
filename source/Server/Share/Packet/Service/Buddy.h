#pragma once

//
// Revo client friend (buddy) protocol.
//
// Every command number and every field offset below was read out of the client
// binary CShell.dll (md5 5467eece716992ec2b609c45b88ea035). The address in each
// comment is the client instruction that reads or writes that field, so any
// later change can be re-checked against the binary instead of guessed.
//
// A block is a 4-byte header (u16 length, u16 command) followed by the payload,
// and CPacket is those 4 bytes, so a member offset here is the block offset
// from the client minus 4.
//
// Client dispatcher: CShell.dll 0x10155510. It reads the command as a signed
// word at block+2 (0x10155558) and switches on it; every case below was taken
// from that switch's jump tables (0x1015a784 for 101..207, 0x1015a848 for
// 302..1002) and then confirmed against the handler body.
//

#ifdef _BUDDY_LAYOUT_TEST
	// CPacket is supplied by the layout test.
#elif defined( _SERVER )
	#include "../../../Jolyo/NJean/Application/Packet.h"
#elif defined( _TESTCLIENT )
	#include "../../../../SAClient/Network/NJean/Application/Packet.h"
#else
	#include "../../Lib_Network/NJean/Application/Packet.h"
#endif

#include <stddef.h>

#define BUDDY_PIN( type, member, offset ) \
	static_assert( offsetof( type, member ) == ( offset ), #type "::" #member " moved" )

namespace Packet {			namespace Service {			namespace Buddy {

//
// 44 bytes of nickname in both directions: the client copies 0x3f bytes from
// the name field (0x1015e2c2, 0x1015dd98) but places the next field 0x2c bytes
// after the name starts, so a longer name would run into it. The clan member
// record uses the same 0x2c stride (0x1015f55d), which is where the size comes
// from.
//
enum						{ s_nNameLen = 44 };

//
// ---- client -> server ------------------------------------------------------
//

//
// 561: add a buddy by nickname.
// Built by the client at 0x1014ecc0. Length word is strlen(name)+6 (0x1014ecf8),
// the flag byte goes to block+4 (0x1014ed08), the name is copied to block+5
// (0x1014ece3) and capped at 41 bytes (0x1014ecec). Both client call sites pass
// flag 0 (0x1008d645, 0x1009e525).
//
struct CQ_Add
:	public					CPacket
{
	enum					{ s_nCode = 561 };

	unsigned char			m_byFlag;
	char					m_strName[ 41 ];
};
BUDDY_PIN( CQ_Add, m_byFlag, 0x04 );
BUDDY_PIN( CQ_Add, m_strName, 0x05 );

//
// 564: the answer to an invite, accept (1) or decline (0).
// Built at 0x10150100: name to block+5 (0x10150115), flag byte to block+4
// (0x10150130). Length stays the fixed 46 from the client command table.
// The popup's Yes/No callback 0x10153b30 pushes 1 (0x10153b43) or 0 (0x10153b4b).
//
struct CQ_InviteAck
:	public					CPacket
{
	enum					{ s_nCode = 564 };

	unsigned char			m_byAccept;
	char					m_strName[ 41 ];
};
BUDDY_PIN( CQ_InviteAck, m_byAccept, 0x04 );
BUDDY_PIN( CQ_InviteAck, m_strName, 0x05 );

//
// 566: remove a buddy by nickname.
// Built at 0x1014fa30: name to block+4 (0x1014fa59), length strlen(name)+6
// (0x1014fa6e). The client also drops the row locally right after sending it
// (0x1008d660), so a silent server would leave the two ends disagreeing.
//
struct CQ_Remove
:	public					CPacket
{
	enum					{ s_nCode = 566 };

	char					m_strName[ 41 ];
};
BUDDY_PIN( CQ_Remove, m_strName, 0x04 );

//
// ---- server -> client ------------------------------------------------------
//

//
// 560: empty the friend list before a reload. Handler 0x1015a5b1 resets the
// list end pointer (0x1015a5b1-0x1015a5b7) and refreshes the three panels.
// No payload.
//
struct SN_ListReset
:	public					CPacket
{
	enum					{ s_nCode = 560 };
};

//
// 525: one friend record. Handler 0x1015e230 copies it into the client's
// 0x80-byte friend entry; the debug line it prints is
// ">> Received friend: %s (Index: %d, Status: %d)" (0x1027bb34) and names two
// of the fields for us.
//
// m_nResult is -1 for a declined invite (0x1015dcc0 tests block+4 against -1 at
// 0x1015dcdf and shows 0x1027e328), 0 otherwise.
// m_nStatus is 0 for offline and 1 for online: 0x1014e870 picks 0x1027b908
// ("has logged out") on 0 and 0x1027b8f8 ("is online") otherwise, and the panel
// sort at 0x10090bd0 / 0x10090cc0 splits the rows on exactly 1 and 0.
//
// m_nField38 .. m_nField4c, m_strClan and m_byFlag are read into the entry
// (0x1015e2c8-0x1015e2f0) but nothing in the client names them. They are sent
// as zero and marked unproven rather than invented.
//
struct SN_Buddy
:	public					CPacket
{
	enum					{ s_nCode = 525 };

	int						m_nResult;
	int						m_nIndex;
	unsigned short			m_nStatus;
	unsigned char			m_byPad0[ 2 ];
	char					m_strName[ s_nNameLen ];
	int						m_nField38;
	int						m_nField3c;
	int						m_nField40;
	int						m_nField44;
	int						m_nField48;
	int						m_nField4c;
	char					m_strClan[ 20 ];
	unsigned char			m_byPad1;
	unsigned char			m_byFlag;
	unsigned char			m_byTail[ 2 ];
};
BUDDY_PIN( SN_Buddy, m_nResult, 0x04 );
BUDDY_PIN( SN_Buddy, m_nIndex,  0x08 );
BUDDY_PIN( SN_Buddy, m_nStatus, 0x0c );
BUDDY_PIN( SN_Buddy, m_strName, 0x10 );
BUDDY_PIN( SN_Buddy, m_nField38, 0x3c );
BUDDY_PIN( SN_Buddy, m_nField3c, 0x40 );
BUDDY_PIN( SN_Buddy, m_nField40, 0x44 );
BUDDY_PIN( SN_Buddy, m_nField44, 0x48 );
BUDDY_PIN( SN_Buddy, m_nField48, 0x4c );
BUDDY_PIN( SN_Buddy, m_nField4c, 0x50 );
BUDDY_PIN( SN_Buddy, m_strClan, 0x54 );
BUDDY_PIN( SN_Buddy, m_byFlag,  0x69 );
//
// the client stops at 0x69; the two tail bytes are struct alignment only and
// are never read, but they are named so no uninitialised padding is sent.
//
BUDDY_PIN( SN_Buddy, m_byTail,  0x6a );
static_assert( sizeof( SN_Buddy ) == 0x6c, "SN_Buddy size" );

//
// 565: one friend changed, or an invite was declined.
// Handler 0x1015dcc0: block+4 (0x1015dcdf), block+8, block+0xc and the name at
// block+0x10 (0x1015dce2). Same head as 525, stops after the name.
//
struct SN_BuddyStatus
:	public					CPacket
{
	enum					{ s_nCode = 565 };

	int						m_nResult;
	int						m_nIndex;
	unsigned short			m_nStatus;
	unsigned char			m_byPad0[ 2 ];
	char					m_strName[ s_nNameLen ];
};
BUDDY_PIN( SN_BuddyStatus, m_nResult, 0x04 );
BUDDY_PIN( SN_BuddyStatus, m_nIndex,  0x08 );
BUDDY_PIN( SN_BuddyStatus, m_nStatus, 0x0c );
BUDDY_PIN( SN_BuddyStatus, m_strName, 0x10 );
static_assert( sizeof( SN_BuddyStatus ) == 0x3c, "SN_BuddyStatus size" );

//
// 562: somebody wants to be your buddy. Handler 0x10156fb2 copies the name from
// block+4 (0x10156fb4) into its popup buffer and opens the yes/no box.
//
struct SN_Invite
:	public					CPacket
{
	enum					{ s_nCode = 562 };

	char					m_strName[ s_nNameLen ];
};
BUDDY_PIN( SN_Invite, m_strName, 0x04 );

//
// 563: the answer to an add request. Handler 0x1015e4a0 switches on the byte at
// block+4 and takes the name from block+5 for the two cases that print one:
//   0  "Invite sent to [%s]. Once they accept, you'll see them in your Buddy
//      List" (0x1027e200)
//   1  GameText 0x61b2a = 400170  "Error: User not found."
//   2  GameText 0x61b2b = 400171  "You are already Buddy with this user."
//   3  GameText 0x61b2c = 400172  "You cannot add yourself as a Buddy."
//   4  GameText 0x61b2d = 400173  "You can't have more than 50 buddies."
//   5  "You can't add any more Buddies..." (0x1027e250), name from block+5
//   6  "[%s] is in a room right now..."    (0x1027e2a8), name from block+5
//   7  "Please wait a few seconds before sending another invite." (0x1027e2ec)
//   8  GameText 0x61b2e = 400174  "Error: Failed to send Buddy request."
// The five GameText strings were read out of the client's own GameText.xml
// (SA_TEXT_* keys quoted below), so these are the words a player reads.
// 400173 is also where the 50 in GameServer::Buddy::s_nMaxFriends comes from:
// the client states the cap itself.
//
struct SN_AddResult
:	public					CPacket
{
	enum					{ s_nCode = 563 };

	unsigned char			m_byResult;
	char					m_strName[ s_nNameLen ];
};
BUDDY_PIN( SN_AddResult, m_byResult, 0x04 );
BUDDY_PIN( SN_AddResult, m_strName,  0x05 );

//
// 567: the answer to a remove. Handler 0x1015dfa0 switches on the byte at
// block+4 and takes the name from block+0xc (0x1015dfd3):
//   0  removed, and the row is dropped from the list (0x1027e3a0)
//   1  "User not found."          (0x1027e3c0)
//   2  "Not in your Buddy list."  (0x1027e3d0)
//   3+ "Failed to remove Buddy."  (0x1027e3e8)
//
struct SN_RemoveResult
:	public					CPacket
{
	enum					{ s_nCode = 567 };

	unsigned char			m_byResult;
	unsigned char			m_byPad0[ 7 ];
	char					m_strName[ s_nNameLen ];
};
BUDDY_PIN( SN_RemoveResult, m_byResult, 0x04 );
BUDDY_PIN( SN_RemoveResult, m_strName,  0x0c );

//
// Copy a client-supplied name out of a block that may be shorter than the
// struct (the client sizes 561 and 566 to the name it sent).
//
inline void
CopyName( CPacket * i_pPacket, char * o_strName, int i_nCap )
{
	//
	// GetLength() is not const on this engine's CPacket, so the pointer is not
	// const either: CopyName only reads the block, it never writes it.
	//
	int nLen				= (int)i_pPacket->GetLength() - 4;
	int nMax				= ( i_nCap < nLen ) ? i_nCap : nLen;
	int i					= 0;
	const char * pSrc		= reinterpret_cast< const char * >( i_pPacket ) + 4;

	if( nMax < 0 )			{ nMax = 0; }
	for( ; i < nMax - 1; i++ )
	{
		o_strName[ i ]		= pSrc[ i ];
		if( pSrc[ i ] == '\0' ) break;
	}
	o_strName[ i ]			= '\0';
}

} /* Buddy */
} /* Service */
} /* Packet */
