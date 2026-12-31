#pragma once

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

namespace Packet {			namespace Service {			namespace Channel {

enum						{ s_nChannelCode = 200 };

struct SN_Info
:	public					CPacket
{
	enum					{ s_nCode = s_nChannelCode + 0 };

	unsigned char			m_byChannelCount;
};

struct SN_Enter
:	public					CPacket
{
	enum					{ s_nCode = s_nChannelCode + 1 };

	// The deployed revo client reads a NUL-terminated channel name at +0xa
	// (flows/02-channels.md, handler 0x10155894, copied with sprintf_s into a
	// 64-byte buffer). The 2009 struct has no name field, so one is added and
	// every sender fills it; an empty name is not fatal - the client then
	// formats "%s-%d" itself - but a name is what the channel list shows.
	enum					{ s_nNameSize = 64 };

	void					SetName( const char * i_strName )
	{
		int i = 0;
		for( ; i < s_nNameSize - 1 && i_strName[ i ] != '\0'; i++ )
		{
			m_strName[ i ]	= i_strName[ i ];
		}
		m_strName[ i ]		= '\0';
		this->SetLength( sizeof( SN_Enter ) - ( s_nNameSize - 1 - i ) );
	}

	unsigned char			m_byIndex;
	unsigned short			m_nMaxUser;
	unsigned short			m_nCurrentUser;

private:
	char					m_strName[ s_nNameSize ];
};

struct CQ_Join
:	public					CPacket
{
	enum					{ s_nCode = s_nChannelCode + 2 };

	unsigned char			m_byChannelIndex;
};

struct SA_Join
:	public					CPacket
{
	enum					{ s_nCode = s_nChannelCode + 3 };

	struct E_RESULT {		enum ENUM {
		SUCCESS				= 0,
		WRONG_INDEX,
		FULL,
	}; /* ENUM */			}; /* E_RESULT */

	unsigned char			m_byResult;
	short					m_nRoomCount;
	short					m_nUserCount;
};

struct CN_Away
:	public					CPacket
{
	enum					{ s_nCode = s_nChannelCode + 4 };
};

// 573 and 574 do not exist in the 2009 sources: they are new in the deployed
// client. 573 is sent when the channel-list screen opens (sender 0x1014fbc0,
// buffer table 0x1016191a), 574 when it closes (0x1014fdd0, 0x10161906).
// Neither has a receive handler in the client (both land on the default
// branch at 0x1015a60f), so they are client-to-server only.
struct CQ_EnterChannel
:	public					CPacket
{
	enum					{ s_nCode = 573 };
};

struct CQ_ExitChannel
:	public					CPacket
{
	enum					{ s_nCode = 574 };
};

struct CN_Refresh
:	public					CPacket
{
	enum					{ s_nCode = s_nChannelCode + 5 };
};

struct CQ_QuickJoin
:	public					CPacket
{
	enum					{ s_nCode = s_nChannelCode + 6 };

	unsigned char			m_byChannelIndex;

};

struct SA_QuickJoin
:	public					CPacket
{
	enum					{ s_nCode = s_nChannelCode + 7 };

	struct E_RESULT {		enum ENUM {
		SUCCESS				= 0,
		FAIL_WRONG_CHANNEL,
		FAIL_CHANNEL_FULL,
	}; /* ENUM */			}; /* E_RESULT */

	unsigned char			m_byResult;

	unsigned char			m_byChannelIndex;
	short					m_nRoomCount;
	short					m_nUserCount;
};

} /* Channel */				} /* Service */				} /* Packet */