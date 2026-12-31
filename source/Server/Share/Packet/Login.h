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

struct SN_MyProperty
:	public					CPacket
{
	enum					{ s_nCode = s_nLoginCode + 6, };

	typedef					::LogicObject::Player::Stock
							STOCK;
	typedef					::LogicObject::Player::Result
							RESULT;
	typedef					::LogicObject::Player::Character
							CHARACTER;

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
		m_strBuff[ i++ ] = 0;
		m_byServerLen	= i;
		for( i; i < 41; i++)
		{
			m_strBuff[ i ]	= strID[ i - m_byServerLen ];
			if( m_strBuff[ i ] == '\0' )
			{
				break;
			}
		}
		m_strBuff[ i ] = '\0';

		this->SetLength( sizeof( SN_MyProperty ) - ( 40 - i ) );
	}

	CHARACTER				m_stRed;
	CHARACTER				m_stBlue;
	RESULT					m_stResult;
	STOCK					m_stStock;
	unsigned char			m_byAge;
	unsigned char			m_bRealName;

	unsigned char			m_byServerLen;
	char					m_strBuff[ 41 ];
};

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
