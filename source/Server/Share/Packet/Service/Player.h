#pragma once

#include <stddef.h>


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
	// EXPERIMENT, not the final layout. The deployed client reads the nickname
	// at +0xd8, not at +0xc: its handler is a thunk at 0x10157637 into
	// 0x1015c870, which loads the packet at 0x1015c899 and passes
	// `lea edi,[esi+0xd8]` to the player record builder at 0x1015c8a7, and the
	// builder copies it byte by byte into the record name at +0xb. A second
	// string sits at +0x101. Everything between the captain flag and the
	// nickname is unnamed here and sent as zero.
	//
	enum					{ s_nNickSize = 0x29 };

	void					SetNick( const char * i_strNick )
	{
		int i;
		for( i = 0; i < s_nNickSize - 1; i++ )
		{
			m_strNick[ i ]	= i_strNick[ i ];
			if( m_strNick[ i ] == '\0' )
			{
				break;
			}
		}
		for( ; i < s_nNickSize; i++ )
		{
			m_strNick[ i ]	= '\0';
		}
		m_byClanNul			= '\0';
		this->SetLength( sizeof( SN_Enter ) );
	}

	int						m_nIndex;
	unsigned char			m_byGrade;
	unsigned char			m_byTeam;
	unsigned char			m_byState;
	bool					m_bCaptain;
	unsigned char			m_aReserved[ 0xd8 - 0xc ];
	char					m_strNick[ s_nNickSize ];
	unsigned char			m_byClanNul;
};

static_assert( sizeof( ::Packet::Service::Player::SN_Enter ) == 0x102,
			   "SN_Enter is 0x102 bytes: the client reads the nickname at +0xd8" );
static_assert( offsetof( ::Packet::Service::Player::SN_Enter, m_strNick ) == 0xd8,
			   "SN_Enter::m_strNick must sit at +0xd8 - lea edi,[esi+0xd8] at 0x1015c8a7" );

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

	typedef					::LogicObject::Player::Result
							RESULT;
	typedef					::LogicObject::Player::Character
							CHARACTER;

	int						m_nIndex;
	CHARACTER				m_stRed;
	CHARACTER				m_stBlue;
	RESULT					m_stResult;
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