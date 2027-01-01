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

namespace Packet {			namespace Service {			namespace Game {

enum						{ s_nGameCode = 300 };

struct SS_Play
:	public					CPacket
{
	enum					{ s_nCode = s_nGameCode + 0 };
};

struct SN_Play
:	public					CPacket
{
	enum					{ s_nCode = s_nGameCode + 1 };

	typedef					::LogicObject::Player::Type
							TYPE;

	void					SetIP( const char * i_strIP )
	{
		for( int i = 0; i < TYPE::s_nIP; i++ )
		{
			m_strIP[ i ]	= i_strIP[ i ];
			if( m_strIP[ i ] == '\0' )
			{
				break;
			}
		}
		m_strIP[ TYPE::s_nIP - 1 ] = '\0';
	}

	int						m_nHostIndex;
    bool					m_bSpectator;
	unsigned short			m_nPort;

	char					m_strIP[ TYPE::s_nIP ];
};

struct NN_Kill
:	public					CPacket
{
	enum					{ s_nCode = s_nGameCode + 2 };

	//
	// Field order taken from the deployed client, not from the 2009 source.
	// The client's own command table gives opcode 302 a block of 28 bytes, and
	// its handler at 0x10158d0f reads: byte at +0x4 (0x10158d44), dword at +0x8
	// (0x10158d49), dword at +0xc (0x10158d43), word at +0x1a (0x10158d35).
	// The ten bytes at 0x10..0x19 are never read by that handler and their
	// meaning is not established: they stay reserved and zero. Do not name them.
	//
	bool					m_bHeadShot;			// 0x04
	int						m_nKiller;				// 0x08
	int						m_nVictim;				// 0x0c
	unsigned char			m_byReserved10[ 10 ];	// 0x10..0x19, unread by the client
	unsigned short			m_nModelID;				// 0x1a
};

static_assert( sizeof( ::Packet::Service::Game::NN_Kill ) == 0x1c,
			   "NN_Kill must be 28 bytes: the client's block for opcode 302 is 28" );
static_assert( offsetof( ::Packet::Service::Game::NN_Kill, m_nModelID ) == 0x1a,
			   "NN_Kill::m_nModelID must sit at 0x1a - client reads the word at 0x10158d35" );

struct NN_Suicide
:	public					CPacket
{
	enum					{ s_nCode = s_nGameCode + 3 };

	int						m_nVictim;

	unsigned short			m_nModelID;
};

struct CN_Timeout
:	public					CPacket
{
	enum					{ s_nCode = s_nGameCode + 4 };
};

struct SN_ResultTotal
:	public					CPacket
{
	enum					{ s_nCode = s_nGameCode + 5 };

	unsigned char			m_byWinnerTeam;
	unsigned char			m_byResultCount;
};

struct SN_ResultPlayer
:	public					CPacket
{
	enum					{ s_nCode = s_nGameCode + 6 };

	//
	// Field order taken from the deployed client, opcode 306. The handler is a
	// thunk at 0x1015858e (`push edi; call 0x1015e5f0`); the callee takes the
	// packet with `mov ebx,[ebp+8]` at 0x1015e5f7 and reads:
	//   word 0x0c (0x1015e5ff), word 0x0a (0x1015e60d), word 0x08 (0x1015e612),
	//   word 0x06 (0x1015e619), byte 0x0e (0x1015e61e), byte 0x04 (0x1015e623),
	//   and the nickname as `lea esi,[ebx+0x11]` at 0x1015e603, pushed at
	//   0x1015e628, 0x1015e671 and 0x1015e694.
	//
	// Everything matched except the nickname, which sat at 0x0f - two bytes early.
	// The client read the name of every player in the result screen from 0x11, so
	// the two bytes at 0x0f..0x10 are reserved rather than a named field.
	//
	// The nickname is a fixed 41 bytes ending at 0x39, and the packet is always
	// sent at sizeof: the client takes a pointer and reads until NUL, so a fixed
	// field with a terminator is safe, and a constant length removes the
	// variable-length trim that has already cost us one name elsewhere.
	//
	unsigned char			m_byTeam;				// 0x04  client byte
	unsigned short			m_nKill;				// 0x06  client word
	unsigned short			m_nDead;				// 0x08  client word
	short					m_nExp;					// 0x0a  client word
	short					m_nMoney;				// 0x0c  client word
	unsigned char			m_byGrade;				// 0x0e  client byte
	unsigned char			m_byReserved0F[ 2 ];	// 0x0f..0x10, not read by the client
	char					m_strNick[ 41 ];		// 0x11..0x39, pointer taken at 0x1015e603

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

		this->SetLength( sizeof( SN_ResultPlayer ) );
	}
};

struct SS_End
:	public					CPacket
{
	enum					{ s_nCode = s_nGameCode + 7 };
};

struct CN_Exit
:	public					CPacket
{
	enum					{ s_nCode = s_nGameCode + 8 };
};

struct SN_ExitFail
:	public					CPacket
{
	enum					{ s_nCode = s_nGameCode + 9 };
};

struct CN_LoadComplate
:	public					CPacket
{
	enum					{ s_nCode = s_nGameCode + 10 };
};

struct NN_Chat
:	public					CPacket
{
	enum					{ s_nCode = s_nGameCode + 11 };

	struct E_TYPE {			enum ENUM {
		ALL					= 0,
		TEAM,
		GHOST_ALL,
		GHOST_TEAM,
	}; /* ENUM */			}; /* E_TYPE */

	void					Set( const char * i_strChatMessage )
	{
		int i;
		for( i = 0; i < 41; i++ )
		{
			strChatMessage[ i ]	= i_strChatMessage[ i ];
			if( strChatMessage[ i ] == '\0' )
			{
				break;
			}
		}
		strChatMessage[ 41 - 1 ] = '\0';

		this->SetLength( sizeof( NN_Chat ) - ( 41 - 1 - i ) );
	}

	const char *			GetMessage() { return strChatMessage; }

	unsigned char			m_byType;

private:
	char					strChatMessage[ 41 ];
};

struct SN_Pause
:	public					CPacket
{
	enum					{ s_nCode = s_nGameCode + 12 };
};

struct SS_ChangeHost
:	public					CPacket
{
	enum					{ s_nCode = s_nGameCode + 13 };
};

struct CN_Bomb
:	public					CPacket
{
	enum					{ s_nCode = s_nGameCode + 14 };

	struct E_TYPE {			enum ENUM {
		DEFUSED				= 0,
		DETONATED,
	}; /* ENUM */			}; /* E_TYPE */

	unsigned char			m_byType;
	int						m_nPlayer;
};

struct SN_RoundResult
:	public					CPacket
{
	enum					{ s_nCode = s_nGameCode + 15 };

	struct E_TYPE {			enum ENUM {
		TIMEOUT					= 0,
		ALL_KILL,
		DEFUSED,
		DETONATED,
		CANCEL,				// Host 선정 실패로 판이 비긴 경우
	}; /* ENUM */			}; /* E_TYPE */

	unsigned char			m_byType;
	unsigned char			m_byWinnerTeam;

	unsigned char			m_byRestRound;
	unsigned char			m_byRedWin;
	unsigned char			m_byBlueWin;
};

struct CN_NextRound
:	public					CPacket
{
	enum					{ s_nCode = s_nGameCode + 16 };
};

struct SS_StartRound
:	public					CPacket
{
	enum					{ s_nCode = s_nGameCode + 17 };
};

struct SS_EndRound
:	public					CPacket
{
	enum					{ s_nCode = s_nGameCode + 18 };
};

//struct SN_CurrentRoundResult
//:	public					CPacket
//{
//	enum					{ s_nCode = s_nGameCode + 19 };
//
//	unsigned char			m_byRedWin;
//	unsigned char			m_byBlueWin;
//};

struct CN_AllKilled
:	public					CPacket
{
	enum					{ s_nCode = s_nGameCode + 20 };

	unsigned char			m_byWinnerTeam;
};

struct CN_BombPlanted
:	public					CPacket
{
	enum					{ s_nCode = s_nGameCode + 22 };

	int						m_nPlanterIndex;

	unsigned int			m_nPlayerID;
	float					m_fDetonateTimer;
	float					m_fTimeBombPosX;
	float					m_fTimeBombPosY;
	float					m_fTimeBombPosZ;
};

struct SN_BombPlanted
:	public					CPacket
{
	enum					{ s_nCode = s_nGameCode + 23 };

	int						m_nPlanterIndex;

	unsigned int			m_nPlayerID;
	float					m_fDetonateTimer;
	float					m_fTimeBombPosX;
	float					m_fTimeBombPosY;
	float					m_fTimeBombPosZ;
};

struct SN_Bomb
:	public					CPacket
{
	enum					{ s_nCode = s_nGameCode + 24 };

	struct E_TYPE {			enum ENUM {
		DEFUSED				= 0,
		DETONATED,
	}; /* ENUM */			}; /* E_TYPE */

	unsigned char			m_byType;
};

struct NN_Radio
:	public					CPacket
{
	enum					{ s_nCode = s_nGameCode + 25 };

	unsigned short			m_nPlayerIndex;
	unsigned short			m_nRadioID;
	unsigned short			m_nTeamID;
};

struct NN_WeaponChange
:	public					CPacket
{
	enum					{ s_nCode = s_nGameCode + 26 };

	unsigned short			m_nPlayerIndex;
	unsigned int			m_nWeaponModel;
	unsigned short			m_nWeaponID;
	unsigned short			m_nAmmoCount;
	unsigned short			m_nAmmoInClip;
};

struct CN_NetLoss
:	public					CPacket
{
	enum					{ s_nCode = s_nGameCode + 27 };

	unsigned char			m_byNetLoss;
};

struct SN_NetLossPlayer
:	public					CPacket
{
	enum					{ s_nCode = s_nGameCode + 28 };

	int						m_nPlayerIndex;
	unsigned char			m_byNetLoss;
};

struct SN_NetLossRoom
:	public					CPacket
{
	enum					{ s_nCode = s_nGameCode + 29 };

	int						m_nRoomIndex;
	unsigned char			m_byNetLoss;
};

struct SN_Exit
	:	public					CPacket
{
	enum					{ s_nCode = s_nGameCode + 30 };

	int						m_nPlayerIndex;
};

struct SN_PlayerInfo
:	public					CPacket
{
	enum					{ s_nCode = s_nGameCode + 40 };

	//
	// Field order taken from the deployed client. Its handler at 0x101588ce
	// reads a byte at +0xc (0x101588d3) and a byte at +0x18 (0x101588ce),
	// plus dword +0x4, word +0x8, word +0xa. That is a count and twelve item
	// codes, not a Character: the server was sending LogicObject::Player::Character
	// (model, head, body) where the client reads m_byCount + m_byItemCode[12].
	//
	int						m_nIndex;				// 0x04
	unsigned short			m_nKill;				// 0x08
	unsigned short			m_nDead;				// 0x0a
	unsigned char			m_byCount;				// 0x0c
	unsigned char			m_byItemCode[ 12 ];		// 0x0d..0x18

	//
	// The client's own copy trims the packet on send by (12 - m_byCount).
	// The server must NOT trim: the client's receive handler reads +0x18
	// unconditionally, so a trimmed packet is shorter than the handler reads.
	//
	void					Optimize()
	{
		char n;
		for( n = 11; n >= 0; n -- )
		{
			if( m_byItemCode[ n ] < 255 )
			{
				break;
			}
		}

		m_byCount			= n + 1;
	}
};

static_assert( sizeof( ::Packet::Service::Game::SN_PlayerInfo ) == 0x1c,
			   "SN_PlayerInfo must be 28 bytes: 4 + 2 + 2 + 1 + 12, padded" );
static_assert( offsetof( ::Packet::Service::Game::SN_PlayerInfo, m_byCount ) == 0x0c,
			   "SN_PlayerInfo::m_byCount must sit at 0x0c - client reads the byte at 0x101588d3" );
static_assert( offsetof( ::Packet::Service::Game::SN_PlayerInfo, m_byItemCode ) == 0x0d,
			   "SN_PlayerInfo::m_byItemCode must start at 0x0d and end at 0x18 - client reads 0x101588ce" );

struct SN_RespawnInfo
:	public					CPacket
{
	enum					{ s_nCode = s_nGameCode + 41 };

	unsigned short			m_nRedKill;
	unsigned short			m_nRedDead;

	unsigned short			m_nBlueKill;
	unsigned short			m_nBlueDead;
};

struct SN_BombInfo
:	public					CPacket
{
	enum					{ s_nCode = s_nGameCode + 42 };

	unsigned char			m_byRound;

	unsigned char			m_byRedWin;
	unsigned char			m_byBlueWin;
};

} /* Channel */				} /* Service */				} /* Packet */