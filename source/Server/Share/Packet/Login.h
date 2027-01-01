#pragma once

#ifdef _SERVER

	#include "../../Jolyo/NJean/Application/Packet.h"
	#include "../LogicObject/Player/Type.h"
	#include "../LogicObject/Player/Character.h"
	#include "../LogicObject/Player/Result.h"
	#include "../LogicObject/Player/Stock.h"

#elif _TESTCLIENT

	#include "../../../SAClient/Network/NJean/Application/Packet.h"
	#include "../LogicObject/Player/Type.h"
	#include "../LogicObject/Player/Character.h"
	#include "../LogicObject/Player/Result.h"
	#include "../LogicObject/Player/Stock.h"

#else

	#include "../Lib_Network/NJean/Application/Packet.h"
	#include "../Lib_LogicObject/Player/Type.h"
	#include "../Lib_LogicObject/Player/Character.h"
	#include "../Lib_LogicObject/Player/Result.h"
	#include "../Lib_LogicObject/Player/Stock.h"

#endif

namespace Packet {			namespace Login {

enum						{ s_nLoginCode	= 100 };

struct CQ_Login
:	public					CPacket
{
	enum					{ s_nCode = s_nLoginCode + 0, };

	typedef					::LogicObject::Player::Type
							TYPE;

	void					Set( const char * i_strIP, const char * i_strUserNo, const char * i_strMemo )
	{
		int i;
		for( i = 0; i < TYPE::s_nIP; i++ )
		{
			m_strIP[ i ]	= i_strIP[ i ];
			if( m_strIP[ i ] == '\0' )
			{
				break;
			}
		}
		m_strIP[ TYPE::s_nIP - 1 ] = '\0';

		for( i = 0; i < TYPE::s_nUserNo; i++ )
		{
			m_strUserNo[ i ]= i_strUserNo[ i ];
			if( m_strUserNo[ i ] == '\0' )
			{
				break;
			}
		}
		m_strUserNo[ TYPE::s_nUserNo - 1 ] = '\0';

		for( i = 0; i < 600 + 1; i++ )
		{
			m_strMemo[ i ]= i_strMemo[ i ];
			if( m_strMemo[ i ] == '\0' )
			{
				break;
			}
		}
		m_strMemo[ 600 ] = '\0';

		this->SetLength( sizeof( CQ_Login ) - ( 601 - 1 - i ) );
	}

	const char *			GetIP() { return m_strIP; }
	const char *			GetUserNo() { return m_strUserNo; }
	const char *			GetMemo() { return m_strMemo; }

private:
	char					m_strIP[ TYPE::s_nIP ];
	char					m_strUserNo[ TYPE::s_nUserNo ];
	char					m_strMemo[ 601 ];

};

// ---------------------------------------------------------------------------
//  The revo client's own login handshake, alongside the 100/101 path above.
//
//  The deployed client does not send CQ_Login. Its first packet is 111 (four
//  bytes, no payload; built as the dword 0x006F0004 at CShell 0x10155435). The
//  server answers 112 with a 32-byte nonce, and the client requires that
//  packet's length word to be 0x24 (CShell 0x1015ede7). The client then sends
//  113, 388 bytes: an RSA-3072-OAEP ciphertext whose private key we do not
//  hold, so it is accepted as opaque (CShell 0x1015f024). The server answers
//  101 exactly as it does for CQ_Login.
// ---------------------------------------------------------------------------
enum						{	s_nPreAuthRequestCode	= 111,
								s_nPreAuthNonceCode		= 112,
								s_nPreAuthProofCode		= 113, };

struct CQ_PreAuthRequest
:	public					CPacket
{
	enum					{ s_nCode = s_nPreAuthRequestCode, };
};

struct SN_PreAuthNonce
:	public					CPacket
{
	enum					{ s_nCode = s_nPreAuthNonceCode, };

	unsigned char			m_byNonce[ 32 ];
};

// The 101 the server sends when it will not log the connection in.
//
// The client reads the result byte at +4 and, for result 12 only, shows the
// NUL-terminated text at +0xc and returns to the login screen (CShell
// 0x1015f30b, 0x1015f32b). The text must not contain the word the client
// tests for at 0x1027b850, which takes its ban path instead.
//
// Layout, which is the same header the client already reads for a successful
// 101: word length, word command, result at +4, three bytes of padding, a
// dword at +8 (unused here), the text at +0xc.
struct SN_LoginRefused
:	public					CPacket
{
	enum					{ s_nCode		= s_nLoginCode + 1,
							  s_nResult		= 12,
							  s_nTextMax	= 120, };

	void					Set( const char * i_strText )
	{
		int i;
		for( i = 0; i < s_nTextMax - 1; i++ )
		{
			m_strText[ i ]	= i_strText[ i ];
			if( m_strText[ i ] == '\0' )
			{
				break;
			}
		}
		m_strText[ s_nTextMax - 1 ] = '\0';

		m_byResult		= (unsigned char)s_nResult;
		m_nIndex		= 0;

		// i is the index of the terminator, so the body is the text plus it.
		this->SetLength( 0x0c + i + 1 );
	}

	unsigned char			m_byResult;
	unsigned char			m_byReserved[ 3 ];
	int						m_nIndex;
	char					m_strText[ s_nTextMax ];
};

struct SA_Login
:	public					CPacket
{
	enum					{ s_nCode = s_nLoginCode + 1, };

	struct E_RESULT {		enum ENUM {
		SUCCESS				= 0,

		FAIL_LOGINED,
		FAIL_LOGINED_DB,
		FAIL_WRONG_ID,
		FAIL_DB,
		FAIL_ADO,
		FAIL_QUERY,
		FAIL_DB_ERROR,

		FAIL_NETMARBLE_TIMEOUT,		// 로그인 시간이 만료되었습니다. 넷마블 웹페이지에서 다시 로그인해주시기 바랍니다
		FAIL_NETMARBLE_DEC,			// 넷마블 복호화 인증 실패
		FAIL_NETMARBLE_WRONG_IP,	// 넷마블 아이피 실패

	}; /* ENUM */			}; /* E_RESULT */

	unsigned char			m_byResult;
	int						m_nIndex;
};

struct SN_Nick
	:	public					CPacket
{
	enum					{ s_nCode = s_nLoginCode + 2, };

	struct E_RESULT {		enum ENUM {
		FAIL_ADO			= 1,
		FAIL_DB1,
		FAIL_DB2,
		FAIL_DB3,
		FAIL_LOGINED,
		EMPTY,
		EXIST,
		BAD_NAME,

	}; /* ENUM */			}; /* E_RESULT */

	unsigned char			m_byResult;
};

struct CN_Nick
	:	public					CPacket
{
	enum					{ s_nCode = s_nLoginCode + 3, };

	typedef					::LogicObject::Player::Type
		TYPE;

	void					Set( const char * i_strNick )
	{
		int i;
		for( i = 0; i < TYPE::s_nUserNick; i++ )
		{
			m_strNick[ i ]= i_strNick[ i ];
			if( m_strNick[ i ] == '\0' )
			{
				break;
			}
		}
		m_strNick[ TYPE::s_nUserNick - 1 ] = '\0';

		this->SetLength( sizeof( CN_Nick ) - ( TYPE::s_nUserNick - 1 - i ) );
	}

	const char *			GetNick() { return m_strNick; }

private:
	char					m_strNick[ TYPE::s_nUserNick ];
};

struct SN_Character
:	public					CPacket
{
	enum					{ s_nCode = s_nLoginCode + 4, };

	struct E_RESULT {		enum ENUM {
		FAIL_ADO			= 1,
		FAIL_DB1,
		FAIL_DB2,
		FAIL_DB3,
		EMPTY,
		
	}; /* ENUM */			}; /* E_RESULT */

	unsigned char			m_byResult;
	int						m_nIndex;
};

struct CN_Character
:	public					CPacket
{
	enum					{ s_nCode = s_nLoginCode + 5, };

	typedef					::LogicObject::Player::Character
							CHARACTER;

	CHARACTER				stRed;
	CHARACTER				stBlue;
};

// ---------------------------------------------------------------------------
//  106 SN_MyProperty - the account block the client loads at login.
//
//  The layout is NOT the one in this file's history, and not the one in the
//  client source under source/Game/ClientShellDLL either: that source is an
//  older variant with no Cash, Clan or Emblem fields. The deployed CShell.dll
//  is the authority. Its 106 handler (0x1015fa40, reached from the 101-207
//  table at 0x1015a7b8 / 0x1015a784) reads, and prints, these offsets:
//
//      +0x04 Model_A x3      +0x10 Model_B x3
//      +0x1c Grade (byte)    +0x1d Nick (string)
//      +0x64 Emblems x5
//      +0x78 Exp    (64-bit) +0x80 Money (64-bit)  +0x88 Cash (64-bit)
//      +0x90 Kill  +0x94 Death  +0x98 HeadKill  +0x9c HeadDead
//      +0xa0 Win   +0xa4 Lose   +0xa8 Draw
//      +0xac MaxKill +0xb0 MaxHeadKill +0xb4 Rank
//      +0x128 Age  +0x129 RealName  +0x12a ServerLen  +0x12b name then ID
//
//  The client prints +0x80 as "Money" and +0x88 as "Cash", but it stores
//  +0x80 into the NX balance (player +0x4e8) and +0x88 into the POINT balance
//  (player +0x4f0) that the shop header draws with "%d P". Our prices are in P,
//  so m_llCash carries the money the shop spends and m_llMoney is left zero.
//
//  The previous struct put Result right after two 12-byte Characters, so the
//  client read our achievement array as its balance and every account showed
//  0 P no matter what the database said. See reports/ for the run that proved it.
// ---------------------------------------------------------------------------
struct SN_MyProperty
:	public					CPacket
{
	enum					{ s_nCode = s_nLoginCode + 6 };

	void					Set( const char * strServerName, const char * strID )
	{
		int i;
		for( i = 0; i < 21; i++ )
		{
			m_strBuff[ i ]	= strServerName[ i ];
			if( m_strBuff[ i ] == '\0' )
			{
				break;
			}
		}
		m_byServerLen		= static_cast< unsigned char >( i + 1 );

		for( i = m_byServerLen; i < 61; i++ )
		{
			m_strBuff[ i ]	= strID[ i - m_byServerLen ];
			if( m_strBuff[ i ] == '\0' )
			{
				break;
			}
		}
		m_strBuff[ i ] = '\0';
	}

	const char *			GetServerName()	{ return m_strBuff; }
	const char *			GetID()			{ return & m_strBuff[ m_byServerLen ]; }

	int						m_nModelA[ 3 ];			// +0x04
	int						m_nModelB[ 3 ];			// +0x10
	unsigned char			m_byGrade;				// +0x1c
	char					m_strNick[ 0x43 ];		// +0x1d .. +0x5f
	int						m_nEmblem[ 5 ];			// +0x60 .. +0x73
	int						m_nPad74;				// +0x74
	__int64					m_llExp;				// +0x78
	__int64					m_llMoney;				// +0x80  NX
	__int64					m_llCash;				// +0x88  POINT (the shop's P)
	int						m_nKill;				// +0x90
	int						m_nDeath;				// +0x94
	int						m_nHeadKill;			// +0x98
	int						m_nHeadDead;			// +0x9c
	int						m_nWin;					// +0xa0
	int						m_nLose;				// +0xa4
	int						m_nDraw;				// +0xa8
	int						m_nMaxKill;				// +0xac
	int						m_nMaxHeadKill;			// +0xb0
	int						m_nRank;				// +0xb4
	unsigned char			m_byUnread[ 0x44 ];		// +0xb8 .. +0xfb
	char					m_strServer[ 0x2c ];	// +0xfc .. +0x127
	unsigned char			m_byAge;				// +0x128
	unsigned char			m_bRealName;			// +0x129
	unsigned char			m_byServerLen;			// +0x12a
	char					m_strBuff[ 21 + 41 ];	// +0x12b
};

static_assert( offsetof( SN_MyProperty, m_nModelA )		== 0x04, "Model_A at 0x04" );
static_assert( offsetof( SN_MyProperty, m_nModelB )		== 0x10, "Model_B at 0x10" );
static_assert( offsetof( SN_MyProperty, m_byGrade )		== 0x1c, "grade at 0x1c" );
static_assert( offsetof( SN_MyProperty, m_strNick )		== 0x1d, "nick at 0x1d" );
static_assert( offsetof( SN_MyProperty, m_nEmblem )		== 0x60, "emblems at 0x60" );
static_assert( offsetof( SN_MyProperty, m_llExp )		== 0x78, "exp at 0x78" );
static_assert( offsetof( SN_MyProperty, m_llMoney )		== 0x80, "money at 0x80" );
static_assert( offsetof( SN_MyProperty, m_llCash )		== 0x88, "cash at 0x88" );
static_assert( offsetof( SN_MyProperty, m_nKill )		== 0x90, "kill at 0x90" );
static_assert( offsetof( SN_MyProperty, m_nDeath )		== 0x94, "death at 0x94" );
static_assert( offsetof( SN_MyProperty, m_nWin )			== 0xa0, "win at 0xa0" );
static_assert( offsetof( SN_MyProperty, m_nLose )		== 0xa4, "lose at 0xa4" );
static_assert( offsetof( SN_MyProperty, m_nDraw )		== 0xa8, "draw at 0xa8" );
static_assert( offsetof( SN_MyProperty, m_nRank )		== 0xb4, "rank at 0xb4" );
static_assert( offsetof( SN_MyProperty, m_strServer )	== 0xfc, "server name at 0xfc" );
static_assert( offsetof( SN_MyProperty, m_byAge )		== 0x128, "age at 0x128" );
static_assert( offsetof( SN_MyProperty, m_bRealName )	== 0x129, "real name at 0x129" );
static_assert( offsetof( SN_MyProperty, m_byServerLen )	== 0x12a, "server length at 0x12a" );
static_assert( offsetof( SN_MyProperty, m_strBuff )		== 0x12b, "strings at 0x12b" );

struct SN_GameResultFail
:	public					CPacket
{
	enum					{ s_nCode = s_nLoginCode + 7, };

	struct E_RESULT {		enum ENUM {
		FAIL_ADO			= 0,
		FAIL_DB1,
		FAIL_DB2,
	}; /* ENUM */			}; /* E_RESULT */

	unsigned char			m_byResult;
};


struct CQ_LoginNetmarble
:	public					CPacket
{
	enum					{ s_nCode = s_nLoginCode + 8, };

	typedef					::LogicObject::Player::Type
							TYPE;

	void					Set( const char * i_strIP, const char * i_strCpCookie, const char * i_strMemo )
	{
		int i;
		for( i = 0; i < TYPE::s_nIP; i++ )
		{
			m_strIP[ i ]	= i_strIP[ i ];
			if( m_strIP[ i ] == '\0' )
			{
				break;
			}
		}
		m_strIP[ TYPE::s_nIP - 1 ] = '\0';

		//int nLen = 0;

		//for( i = 0; i < 1024 * 2; i++ )
		//{
		//	m_strCpCookie[ i ]= i_strCpCookie[ i ];
		//	if( m_strCpCookie[ i ] == '\0' )
		//	{
		//		break;
		//	}
		//	nLen ++;
		//}
		//m_strCpCookie[ 1024 * 2 - 1 ] = '\0';


		//for( i = 0; i < 600 + 1; i++ )
		//{
		//	m_strMemo[ i ]= i_strMemo[ i ];
		//	if( m_strMemo[ i ] == '\0' )
		//	{
		//		break;
		//	}
		//	nLen ++;
		//}
		//m_strMemo[ 600 ] = '\0';

//		this->SetLength( sizeof( CQ_Login ) - ( 601 - 1 - i ) );

//		this->SetLength( sizeof( CQ_LoginNetmarble ) - ( 1024 * 2 - 1 + 601 - 1 - nLen ) );
	
	
//		int i;
		for( i = 0; i < 1024 * 2; i++ )
		{
			m_strBuff[ i ]	= i_strCpCookie[ i ];
			if( m_strBuff[ i ] == '\0' )
			{
				break;
			}
		}
		m_byCpCookie		= i + 1;

		for( i = m_byCpCookie; i < 601; i++ )
		{
			m_strBuff[ i ]= i_strMemo[ i - m_byCpCookie ];
			if( m_strBuff[ i ] == '\0' )
			{
				break;
			}
		}
		m_strBuff[ i ] = '\0';

		this->SetLength( sizeof( CQ_LoginNetmarble ) - ( 2048 + 601 - 1 - i ) );
	}

	const char *			GetIP() { return m_strIP; }
//	const char *			GetCpCookie() { return m_strCpCookie; }
	const char *			GetCpCookie() { return m_strBuff; }
	const char *			GetMemo() { return & m_strBuff[ m_byCpCookie ]; }

private:
	char					m_strIP[ TYPE::s_nIP ];
	unsigned char			m_byCpCookie;
	char					m_strBuff[ 1024 * 2 + 601 ];
};

struct SN_Ranking
:	public					CPacket
{
	enum					{ s_nCode = s_nLoginCode + 9, };

	void					SetText( const char * i_strText )
	{
		int i;
		for( i = 0; i < 257; i++ )
		{
			m_strText[ i ]	= i_strText[ i ];
			if( m_strText[ i ] == '\0' )
			{
				break;
			}
		}
		m_strText[ i ] = '\0';

		this->SetLength( sizeof( SN_Ranking ) - ( 257 - 1 - i ) );
	}

	char					m_strText[ 257 ];

};

} /* Login */				} /* Packet */
