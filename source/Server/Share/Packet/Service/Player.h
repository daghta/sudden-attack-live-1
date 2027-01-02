#pragma once

#include <stddef.h>	// offsetof, for the static_assert pins below

#ifdef _SERVER

	#include "../../../Jolyo/NJean/Application/Packet.h"
	#include "../../LogicObject/Player/Type.h"
	#include "../../LogicObject/Player/Character.h"
	#include "../../LogicObject/Player/Result.h"
	#include "../../LogicObject/Player/Stock.h"

#elif _TESTCLIENT

	#include "../../../../SAClient/Network/NJean/Application/Packet.h"
	#include "../../LogicObject/Player/Type.h"
	#include "../../LogicObject/Player/Character.h"
	#include "../../LogicObject/Player/Result.h"
	#include "../../LogicObject/Player/Stock.h"

#else

	#include "../../Lib_Network/NJean/Application/Packet.h"
	#include "../../Lib_LogicObject/Player/Type.h"
	#include "../../Lib_LogicObject/Player/Character.h"
	#include "../../Lib_LogicObject/Player/Result.h"
	#include "../../Lib_LogicObject/Player/Stock.h"

#endif

namespace Packet {			namespace Service {			namespace Player {

enum						{ s_nPlayerCode = 500 };

struct SN_Enter
:	public					CPacket
{
	enum					{ s_nCode = s_nPlayerCode + 0 };

	//
	// Field order taken from the deployed client, opcode 500. Its handler is a
	// thunk at 0x10157637 (`push edi; call 0x1015c870`); that callee loads the
	// packet with `mov esi,[ebp+8]` at 0x1015c899 and reads exactly these
	// offsets: dword +0x4 (0x1015c900), byte +0x8, +0x9, +0xa, +0xb
	// (0x1015c8f4, 0x1015c8ee, 0x1015c8e9, 0x1015c8e4), dwords +0x10, +0x14,
	// +0x18, +0x1c, +0x20 (0x1015c8c6..0x1015c8ba), dwords +0x28, +0x2c
	// (0x1015c8cc, 0x1015c8c9), dwords +0x40, +0x44, +0x48 (0x1015c8e1,
	// 0x1015c8de, 0x1015c8d2), dwords +0x50, +0x54, +0x58, +0x5c (0x1015c8db,
	// 0x1015c8d8, 0x1015c8d5, 0x1015c8cf), dwords +0x6c, +0x70 (0x1015c8fc,
	// 0x1015c8f9), a pointer taken to +0xac (0x1015c915), a byte at +0xd5
	// (0x1015c8b2), a pointer taken to +0xd8 (0x1015c8a7) and a pointer taken to
	// +0x101 (0x1015c8a1).
	//
	// The nickname is the string at +0xd8, not the old +0xc: the callee pushes
	// that pointer at 0x1015c8ff and the player-record builder at 0x10099740
	// copies it byte by byte into its record at +0xb (loop 0x10099800..0x1009980b).
	// The string at +0x101 is copied into the same record at +0x34
	// (loop 0x10099814..0x1009981f). Both are NUL terminated.
	//
	// The two 41-byte fields at 0xac and 0xd8 are exactly 0x29 bytes apart, and
	// 41 is the game's own nick size (LogicObject::Player::Type::s_nUserNick),
	// which is why they are sized that way here. Everything between +0xc and
	// +0xab is unread by name but holds the dwords the client reads above, so it
	// stays a reserved block rather than being invented as fields.
	//
	int						m_nIndex;				// 0x04  client dword
	unsigned char			m_byGrade;				// 0x08  client byte
	unsigned char			m_byTeam;				// 0x09  client byte
	unsigned char			m_byState;				// 0x0a  client byte
	bool					m_bCaptain;				// 0x0b  client byte
	unsigned char			m_byReserved0C[ 0xa0 ];	// 0x0c..0xab, dwords read at 0x10..0x70
	unsigned char			m_szReservedAC[ 41 ];	// 0xac..0xd4, pointer taken at 0x1015c915
	unsigned char			m_byReservedD5;			// 0xd5
	unsigned char			m_byReservedD6[ 2 ];	// 0xd6..0xd7
	char					m_strNick[ 41 ];		// 0xd8..0x100, copied into record+0xb
	char					m_szClan[ 1 ];			// 0x101, the clan line the room list draws under the nickname, variable length

	void					SetNick( const char * i_strNick )
	{
		int i;
		for( i = 0; i < 41; i ++ )
		{
			m_strNick[ i ]	= i_strNick[ i ];
			if( m_strNick[ i ] == '\0' )
			{
				break;
			}
		}
		m_strNick[ 40 ]		= '\0';

		//
		// The client reads +0x101 unconditionally, so the packet is never sent
		// shorter than this struct: an empty tail keeps it at sizeof( SN_Enter ),
	// which is 0x104 - 0x101 for the tail byte plus 2 bytes of tail padding.
		//
		m_szClan[ 0 ]		= '\0';

		this->SetLength( sizeof( SN_Enter ) );
	}
};

static_assert( sizeof( ::Packet::Service::Player::SN_Enter ) == 0x104,
			   "SN_Enter must be 0x104 bytes: 0x101 is the last byte the client reads, and the struct pads to 4" );
static_assert( offsetof( ::Packet::Service::Player::SN_Enter, m_strNick ) == 0xd8,
			   "SN_Enter::m_strNick must sit at 0xd8 - client 0x1015c8a7/0x1015c8ff" );
static_assert( offsetof( ::Packet::Service::Player::SN_Enter, m_szClan ) == 0x101,
			   "SN_Enter::m_szClan must sit at 0x101 - client 0x1015c8a1; it is the clan line the room list draws" );
static_assert( offsetof( ::Packet::Service::Player::SN_Enter, m_byReservedD5 ) == 0xd5,
			   "SN_Enter byte at 0xd5 - client 0x1015c8b2" );

struct SN_Leave
:	public					CPacket
{
	enum					{ s_nCode = s_nPlayerCode + 1 };

	int						m_nPlayerIndex;

};

struct SN_EnterLobby
:	public					CPacket
{
	enum					{ s_nCode = s_nPlayerCode + 2 };

	typedef					::LogicObject::Player::Type
							TYPE;

	// The deployed client reads the nick at +0x29, not at +0xc where the 2009
	// struct puts it, and a second, 11-byte string at +0x52 after the nick
	// (handler 0x101574d1: &+0x29 is the nick pointer, &+0x52 the blob, and the
	// twelve arguments go to 0x1008aaa0, which builds a 0x68-byte user object).
	//
	// The fields the 2009 struct has keep their offsets - index at +4, grade at
	// +8, team at +9, state at +0xa, captain at +0xb - and the bytes between
	// them and the nick are seven dwords and a byte whose meaning is NOT
	// established. They are carried as zero. What each one does is not guessed
	// here: the client will draw the row from whatever they encode.
	void					SetNick( const char * i_strNick )
	{
		int i;
		for( i = 0; i < TYPE::s_nUserNick; i++ )
		{
			m_strNick[ i ]	= i_strNick[ i ];
			if( m_strNick[ i ] == '\0' )
			{
				break;
			}
		}
		m_strNick[ TYPE::s_nUserNick - 1 ] = '\0';

		// No trimming: the blob at +0x52 sits after the nick, so the packet is
		// always the full 0x5d bytes and the nick's tail stays zero.
		this->SetLength( sizeof( SN_EnterLobby ) );

		// The unknown fields are zeroed here so every sender gets the same
		// packet: Build<> only sets the length and the command, so without
		// this they would carry whatever the previous packet left in the
		// builder's static buffer.
		m_nExtra0c				= 0;
		m_nExtra10				= 0;
		m_nExtra14				= 0;
		m_nExtra18				= 0;
		m_nExtra1c				= 0;
		m_nExtra20				= 0;
		m_nExtra24				= 0;
		m_byExtra28				= 0;
		for( int b = 0; b < 11; b++ )
		{
			m_strMark52[ b ]	= 0;
		}
	}

	int						m_nIndex;			// +0x04
	unsigned char			m_byGrade;			// +0x08
	unsigned char			m_byTeam;			// +0x09
	unsigned char			m_byState;			// +0x0a
	bool					m_bCaptain;			// +0x0b
	int						m_nExtra0c;			// +0x0c  unknown, this build only
	int						m_nExtra10;			// +0x10  unknown
	int						m_nExtra14;			// +0x14  unknown
	int						m_nExtra18;			// +0x18  unknown
	int						m_nExtra1c;			// +0x1c  unknown
	int						m_nExtra20;			// +0x20  unknown
	int						m_nExtra24;			// +0x24  unknown
	unsigned char			m_byExtra28;		// +0x28  unknown
	char					m_strNick[ TYPE::s_nUserNick ];	// +0x29
	char					m_strMark52[ 11 ];	// +0x52  a short string, this build only

};

struct SN_LeaveLobby
:	public					CPacket
{
	enum					{ s_nCode = s_nPlayerCode + 3 };

	int						m_nPlayerIndex;

};

struct NN_ChangeTeam
:	public					CPacket
{
	enum					{ s_nCode = s_nPlayerCode + 4 };

	int						m_nIndex;
	unsigned char			m_byTeam;
};

struct SN_ChangeTeamOnStart
:	public					CPacket
{
	enum					{ s_nCode = s_nPlayerCode + 5 };

	int						m_nIndex;
	unsigned char			m_byTeam;
};

struct SN_ChangeTeamOnGame
:	public					CPacket
{
	enum					{ s_nCode = s_nPlayerCode + 6 };

	typedef					::LogicObject::Player::Character
							CHARACTER;

	int						m_nIndex;
	unsigned char			m_byTeam;
	CHARACTER				m_stCharacter;
};

struct SS_ChangeTeam
:	public					CPacket
{
	enum					{ s_nCode = s_nPlayerCode + 7 };
};

struct SN_ChangeTeamFail
:	public					CPacket
{
	enum					{ s_nCode = s_nPlayerCode + 8 };

	struct E_RESULT {		enum ENUM {
		FAIL				= 1,
	}; /* ENUM */			}; /* E_RESULT */

	unsigned char			m_byResult;
};

struct CQ_Find
:	public					CPacket
{
	enum					{ s_nCode = s_nPlayerCode + 9 };

	typedef					::LogicObject::Player::Type
							TYPE;

	void					SetNick( const char * i_strNick )
	{
		int i;
		for( i = 0; i < TYPE::s_nUserNick; i++ )
		{
			m_strNick[ i ]	= i_strNick[ i ];
			if( m_strNick[ i ] == '\0' )
			{
				break;
			}
		}
		m_strNick[ TYPE::s_nUserNick - 1 ] = '\0';

		this->SetLength( sizeof( CQ_Find ) - ( TYPE::s_nUserNick - 1 - i ) );
	}

	const char *			GetNick() { return m_strNick; }

private:
	char					m_strNick[ TYPE::s_nUserNick ];
};

struct SA_Find
:	public					CPacket
{
	enum					{ s_nCode = s_nPlayerCode + 10 };

	struct E_RESULT {		enum ENUM {
		FAIL				= 0,

		CHANNEL,
		LOBBY,
		ROOM,
		PLAY,
	}; /* ENUM */			}; /* E_RESULT */

	unsigned char			m_byResult;
	unsigned char			m_byChannelIndex;
	short					m_nRoomIndex;

};

struct NN_Whisper
:	public					CPacket
{
	enum					{ s_nCode = s_nPlayerCode + 11 };

	typedef					::LogicObject::Player::Type
							TYPE;

	void					Set( const char * i_strNick, const char * i_strChat )
	{
		int i;
		for( i = 0; i < TYPE::s_nUserNick; i++ )
		{
			m_strBuff[ i ]	= i_strNick[ i ];
			if( m_strBuff[ i ] == '\0' )
			{
				break;
			}
		}
		m_byNickLength		= i + 1;

		for( i = m_byNickLength; i < 41; i++ )
		{
			m_strBuff[ i ]= i_strChat[ i - m_byNickLength ];
			if( m_strBuff[ i ] == '\0' )
			{
				break;
			}
		}
		m_strBuff[ i ] = '\0';

		this->SetLength( sizeof( NN_Whisper ) - ( TYPE::s_nUserNick + 41 - 1 - i ) );
	}
	const char *			GetNick() { return m_strBuff; }
	const char *			GetChat() { return & m_strBuff[ m_byNickLength ]; }

private:
	unsigned char			m_byNickLength;
	char					m_strBuff[ TYPE::s_nUserNick + 41 ];
};

struct SN_WhisperFail
:	public					CPacket
{
	enum					{ s_nCode = s_nPlayerCode + 12 };

	typedef					::LogicObject::Player::Type
							TYPE;

	struct E_RESULT {		enum ENUM {
		NOT_EXIST			= 0,
		INVENTORY,
	}; /* ENUM */			}; /* E_RESULT */

	void					SetNick( const char * i_strNick )
	{
		int i;
		for( i = 0; i < TYPE::s_nUserNick; i++ )
		{
			m_strNick[ i ]	= i_strNick[ i ];
			if( m_strNick[ i ] == '\0' )
			{
				break;
			}
		}
		m_strNick[ TYPE::s_nUserNick - 1 ] = '\0';

		this->SetLength( sizeof( SN_WhisperFail ) - ( TYPE::s_nUserNick - 1 - i ) );
	}

	unsigned char			m_byResult;
	char					m_strNick[ TYPE::s_nUserNick ];
};

struct CN_Out
:	public					CPacket
{
	enum					{ s_nCode = s_nPlayerCode + 13 };

	int						m_nIndex;
};

struct SS_Out
:	public					CPacket
{
	enum					{ s_nCode = s_nPlayerCode + 14 };
};

struct SN_Out
:	public					CPacket
{
	enum					{ s_nCode = s_nPlayerCode + 15 };

	short					m_nRoomCount;
	short					m_nUserCount;
};

struct CN_Info
:	public					CPacket
{
	enum					{ s_nCode = s_nPlayerCode + 16 };

	int						m_nIndex;
};

struct SN_Info
:	public					CPacket
{
	enum					{ s_nCode = s_nPlayerCode + 17 };

	//
	// Layout re-derived from the deployed client, opcode 517, after the first
	// version proved the size but not the offsets (the popup printed a number
	// where the name goes). Handler: thunk 0x10159053 -> 0x10160cb0, which
	// requires the length word to be exactly 0x130 (0x10160cd1..0x10160cd6).
	//
	// THE NAME IS AT 0xe9. The handler does `lea ecx,[edi+0xe8]; call 0x10238fa0`
	// at 0x10160cee/0x10160cf4; 0x10238fa0 is `lea eax,[ecx+1]; ret`, so it hands
	// 0x100913a0 a pointer to packet+0xe9 as the first argument. That function then
	// uses it as a lookup key - it compares it against every player record's name
	// at [record+4] via 0x10259574 (0x100913fe..0x10091441) - and falls back to
	// something else when the name matches nothing, which is what printed as a long
	// number in the identity line while we were sending zeros there.
	//
	// THE RECORD LINE DOES NOT READ 0x112. The handler takes `lea ecx,[edi+0xe8]; call
	// 0x10238f90` (0x10160d82); 0x10238f90 is `lea eax,[ecx+0x2a]; ret`, i.e.
	// packet+0x112. 0x100913a0 reads five dwords off it - [eax], [eax+4], [eax+8],
	// [eax+0xc], [eax+0x10] at 0x1009149c..0x10091490 - and passes them to the popup
	// setup at 0x1004a070 as its third argument. The panel moves that block elsewhere
	// (0x1004a1ba..0x1004a1c6) and never prints it as the record: neither of the two
	// record strings reads it. What it renders is not established, so the block stays
	// in the layout and is sent as zero.
	//
	// THE RECORD LINE READS 0x50, 0x54, 0x60, 0x64 AND 0x68. The arithmetic in
	// 0x1004a0d0..0x1004a1b5 proves what each one is:
	//   - 0x10262698 '%u / %u (%u%%)' at 0x1004a1af prints [ebp+0x14] / [ebp+0x18], and
	//     the percentage is [ebp+0x14]*100/([ebp+0x14]+[ebp+0x18]), computed at
	//     0x1004a14a..0x1004a16c. Those two arguments are packet 0x50 and 0x54.
	//   - 0x10262674 '%I64u Matches W:%u L:%u (%u%%)' at 0x1004a192 prints the 64-bit
	//     sum of [ebp+0x1c]+[ebp+0x20]+[ebp+0x24] as the total (0x1004a0f9..0x1004a114),
	//     [ebp+0x1c] as W, [ebp+0x20] as L, and the percentage as [ebp+0x1c]*100 divided
	//     by that same sum (0x1004a11a..0x1004a13e). Those three arguments are packet
	//     0x60, 0x64 and 0x68, so the third one is a third counted category - draws - and
	//     not the total, which the client adds up itself.
	//
	// The byte at 0xe8 is NOT read on this path: the handler calls only +1 (name)
	// and +0x2a (record block) on the object at 0xe8. Its getter 0x10238fe0 is
	// used elsewhere, on other objects, so nothing here says whether it is a count
	// or a length - it is reserved and sent as zero. The getters at +2 and +3 read
	// the bytes at 0xea and 0xeb, which fall inside the name buffer, so they are
	// the name's second and third characters, not separate fields.
	//
	// 41 bytes of name from 0xe9 end exactly at 0x112, which is where the record
	// block starts - that is why the name is sized 41.
	//
	int						m_nIndex;					// 0x04  client dword
	unsigned char			m_byReserved08[ 0x0c ];		// 0x08..0x13 (byte read at 0x08, see below)
	unsigned char			m_byReserved14;				// 0x14  client byte
	unsigned char			m_byReserved15[ 0x0b ];		// 0x15..0x1f
	unsigned char			m_byReserved20[ 0x30 ];		// 0x20..0x4f  read as dwords, meaning not established
	int						m_nKill;				// 0x50  first number of the '%u / %u' pair line
	int						m_nDeath;				// 0x54  second number of that pair line
	unsigned char			m_byReserved58[ 8 ];		// 0x58..0x5f  two dwords the handler reads, meaning not established
	int						m_nWin;					// 0x60  W: on the record line
	int						m_nLose;				// 0x64  L: on the record line
	int						m_nDraw;				// 0x68  third term of the Matches total
	unsigned char			m_byReserved6C[ 0x51 ];		// 0x6c..0xbc
	unsigned char			m_byReservedBD[ 0x28 ];		// 0xbd..0xe4
	unsigned char			m_byReservedE5;				// 0xe5  client byte
	unsigned char			m_byReservedE6[ 2 ];		// 0xe6..0xe7
	unsigned char			m_byReservedE8;				// 0xe8  not read on this path; sent zero
	char					m_szName[ 41 ];				// 0xe9..0x111  the name the popup looks up
	//
	// The block at 0x112 is not 4-byte aligned, so it is held as bytes. Nothing on
	// the record line reads it: the client reads five dwords there (0x10091490..
	// 0x1009149c) and hands them to the panel as its third argument. Sent as zero.
	//
	unsigned char			m_byRecord112[ 20 ];		// 0x112..0x125 read by the client, not the record line
	unsigned char			m_byReserved126;			// 0x126
	unsigned char			m_byReserved127;			// 0x127 client byte
	char					m_szReserved128[ 8 ];		// 0x128..0x12f string, pointer taken at 0x10160d20

	void					SetName( const char * i_strName )
	{
		int i;
		for( i = 0; i < 41; i ++ )
		{
			m_szName[ i ]	= i_strName[ i ];
			if( m_szName[ i ] == '\0' )
			{
				break;
			}
		}
		m_szName[ 40 ]		= '\0';
	}
};

	//
	// 556 - the packet the client's player popup reads. It is NOT 517: the client's
	// dispatcher (0x10155510, jump table 0x1015a784) has 517's case at 0x10159053,
	// which sets up the achievement panel, and 556's case at 0x1015905e, which calls
	// the popup drawer 0x10059430 directly. Everything below is what that case and
	// that drawer read.
	//
	// 0x1015905e: call 0x10153b80, which must return 3; the popup panel object at
	// [0x10306d00] must exist with [+0x38] == 1; then it pushes
	//   [edi+0x6c], [edi+0x58], [edi+0x3c], [edi+0x38], [edi+0x68], [edi+0x64],
	//   [edi+0x60], [edi+0x54], [edi+0x50]
	// and, as the first argument, lea eax,[edi+0xe9] - the name - then calls the
	// drawer. In drawer order the arguments are: name, kills, deaths, wins, losses,
	// draws, then 0x38, 0x3c, 0x58 and 0x6c.
	//
	// What the drawer does with them (0x10059430):
	//   - 0x38 and 0x3c are one __int64: they are pushed as the value to _i64toa
	//     (IAT 0x10259418) and drawn after a label on the clan line.
	//   - '%d<label> %d<label> %d<label> (%d%%) %d / %d K/D' (0x10264450) prints wins, losses,
	//     draws, wins*100/(wins+losses+draws), kills and deaths.
	//   - 0x58 is printed on its own with a label ('%d ...', 0x10264478).
	//   - 0x6c is an index into the client's own list at [0x1030934c]+0x1194; that
	//     entry's +0x2c4 string is drawn as the panel's title line. It is a
	//     client-side lookup key, not text, and the server has no such index.
	//   - the name at 0xe9 is drawn with strlen, so it must be terminated inside
	//     the packet.
	//
	// SIZE: the 556 case checks no length, unlike 517 whose handler demands exactly
	// 0x130. The hard constraints are the highest offset read (0x6c + 4 = 0x70) and
	// a terminated name at 0xe9, so 0xea bytes is the floor. This is sized 0x130 to
	// match 517: same family, and that size already passes the client's reader.
	//
struct SN_PlayerPopup
:	public					CPacket
{
	enum					{ s_nCode = s_nPlayerCode + 56 };

	unsigned char			m_byReserved04[ 0x34 ];		// 0x04..0x37  not read by this case
	__int64					m_llValue38;				// 0x38..0x3f  drawn through _i64toa
	unsigned char			m_byReserved40[ 0x10 ];		// 0x40..0x4f
	int						m_nKill;					// 0x50  kills
	int						m_nDeath;					// 0x54  deaths
	int						m_nCount58;					// 0x58  printed alone with a label
	unsigned char			m_byReserved5C[ 4 ];		// 0x5c..0x5f
	int						m_nWin;						// 0x60  wins
	int						m_nLose;					// 0x64  losses
	int						m_nDraw;					// 0x68  draws
	int						m_nLookup6C;				// 0x6c  index into a client-side list
	unsigned char			m_byReserved70[ 0x79 ];		// 0x70..0xe8
	char					m_szName[ 0x47 ];			// 0xe9..0x12f  the popup's name

	void					SetName( const char * i_strName )
	{
		int i;
		for( i = 0; i < 0x47; i ++ )
		{
			m_szName[ i ]	= i_strName[ i ];
			if( m_szName[ i ] == '\0' )
			{
				break;
			}
		}
		m_szName[ 0x46 ]	= '\0';
	}
};


struct SN_Result
:	public					CPacket
{
	enum					{ s_nCode = s_nPlayerCode + 18 };

	typedef					::LogicObject::Player::Result
							RESULT;

	unsigned char			m_byGrade;
	RESULT					m_stResult;
};

} /* Player */				} /* Service */				} /* Packet */