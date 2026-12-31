#include "StdAfx.h"

#include "./OnAchievement.h"

#include "../IPlayer.h"
#include "../Query.h"
#include "../Player/Memento.h"
#include "../Player/Achievement/Cast.h"

#include "../../Dispatcher/ITime.h"
#include "../../Dispatcher/IConsole.h"

namespace GameServer {		namespace NoneResponser {

OnAchievement::OnAchievement()
{
}

OnAchievement::~OnAchievement()
{
}

// ---------------------------------------------------------------------------
//  REQ_ACH_READ -> SP_GS_GM_ACH_CLIENT_R
//
//  The procedure returns one row per slot as "packet|slot|value", rows
//  separated by CR, the same shape SP_GS_GM_LEVEL_R and SP_GS_GM_RANK_R use.
//  The row's packet and slot decide where the value goes in the player's
//  stock; nothing here assumes the rows arrive in order.
//
//  When the rows are in, the four blocks are sent. This runs after the state
//  has become READY, so the client is fully logged in before it sees them.
// ---------------------------------------------------------------------------
void
OnAchievement::OnRead( IQUERY * i_pQuery )
{
	typedef					Query::Result
							RESULT;
	typedef					String< ::LogicObject::Player::Type::s_nUserNo >
							USERNO;

	Assert( i_pQuery->GetCode() == RESULT::E_CODE::REQ_ACH_READ );

	INT nResult				= -99;
	USERNO strUserNo;
	const char * pRows		= NULL;

	// STRING is String<256> and the rows can be longer than that, so the raw
	// string is read the same way the level table is (OnLevel.cpp) and copied
	// into a buffer of our own before it is parsed.
	char szRows[ 1024 ];
	szRows[ 0 ]				= '\0';

	try
	{
		strUserNo			= USERNO( IQUERY::IRESPONSER()->ReadString( i_pQuery, STRING( "@i_user_no" ) ).GetCSTR() );
		nResult				= IQUERY::IRESPONSER()->ReadInt( i_pQuery, STRING( "@o_sp_rtn" ) );
		if( nResult == 0 )
		{
			pRows			= IQUERY::IRESPONSER()->ReadRawString( i_pQuery, STRING( "@o_result_str" ) );
		}
	}
	catch( _com_error & e )
	{
		::_bstr_t clsSource( e.Source() );
		::_bstr_t clsDetail( e.Description() );

		STRING strSource;
		STRING strDetail;
		strSource.Printf( "Dev\t[RESP_ERR] Source: %s\r\n", static_cast< CHAR * >( clsSource ) );
		strDetail.Printf( "Dev\t[RESP_ERR] Detail: %s\r\n", static_cast< CHAR * >( clsDetail ) );

		::Dispatcher::ICONSOLE()->Write( strSource );
		::Dispatcher::ICONSOLE()->Write( strDetail );

		nResult				= -99;
	}
	catch( ... )
	{
		nResult				= -99;
	}

	if( i_pQuery->GetResult() == IQUERY::E_RESULT::FAIL )
	{
		nResult				= -99;
	}

	String< 1024 > strDbLog;
	strDbLog.Printf( "DB\t%s\t%s\t%d\t%s",
							::Dispatcher::ITIME()->GetTime().GetCSTR(),
							"SP_GS_GM_ACH_CLIENT_R",
							nResult,
							i_pQuery->GetLog().GetCSTR() );
	::Dispatcher::ICONSOLE()->WriteUnsafe( strDbLog.GetCSTR() );

	if( nResult != 0 )
	{
		// No rows means no values. The player keeps zeros, which the client
		// draws as not earned; it is not an error the player should see.
		return;
	}

	if( pRows != NULL )
	{
		strncpy_s( szRows, sizeof( szRows ), pRows, sizeof( szRows ) - 1 );
	}

	IPlayer * pPlayer		= IPlayer::ICONTAINER()->FindUserNo( strUserNo );
	if( pPlayer == NULL )
	{
		return;
	}

	typedef					::LogicObject::Player::Stock
							STOCK;
	STOCK &					stStock = pPlayer->GetMemento()->GetStock();

	char * p				= szRows;
	while( * p != '\0' )
	{
		// packet|slot|value, then CR or the end of the string.
		char * pRow			= p;
		char * pEnd			= p;
		int nPacket			= static_cast< int >( strtol( p, & pEnd, 10 ) );
		p					= pEnd;
		if( * p == '|' )
		{
			p ++;
		}
		int nSlot			= static_cast< int >( strtol( p, & pEnd, 10 ) );
		p					= pEnd;
		if( * p == '|' )
		{
			p ++;
		}
		int nValue			= static_cast< int >( strtol( p, & pEnd, 10 ) );
		p					= pEnd;
		while( * p == '\r' || * p == '\n' )
		{
			p ++;
		}

		// A row that moved nowhere would loop for ever; skip one byte and
		// let the next iteration try again.
		if( p == pRow )
		{
			p ++;
			continue;
		}

		int nBase			= -1;
		switch( nPacket )
		{
		case 661 : nBase	= 0;	break;
		case 662 : nBase	= 6;	break;
		case 663 : nBase	= 10;	break;
		case 664 : nBase	= 16;	break;
		default  : nBase	= -1;	break;
		}

		if( nBase < 0 )
		{
			continue;
		}

		int nIndex			= nBase + nSlot;
		if( nIndex < 0 || nIndex >= STOCK::s_nAchCount )
		{
			continue;
		}

		stStock.m_nAch[ nIndex ]	= ( nValue < 0 ) ? 0 : nValue;
	}

	// From here on the stock holds what the database holds, so a match end
	// may write it back. Until here it must not.
	stStock.m_bAchLoaded	= true;

	::GameServer::Player::Achievement::Cast( pPlayer );
}

// ---------------------------------------------------------------------------
//  REQ_ACH_WRITE -> SP_GS_GM_ACH_CLIENT_W
//  Nothing to read back: the values were computed at match end and the
//  procedure clamps and stores them. The line goes in the DB log like every
//  other write, so a run can show that it happened.
// ---------------------------------------------------------------------------
void
OnAchievement::OnWrite( IQUERY * i_pQuery )
{
	typedef					Query::Result
							RESULT;

	Assert( i_pQuery->GetCode() == RESULT::E_CODE::REQ_ACH_WRITE );

	INT nResult				= -99;
	try
	{
		nResult				= IQUERY::IRESPONSER()->ReadInt( i_pQuery, STRING( "@o_sp_rtn" ) );
	}
	catch( ... )
	{
		nResult				= -99;
	}

	if( i_pQuery->GetResult() == IQUERY::E_RESULT::FAIL )
	{
		nResult				= -99;
	}

	String< 1024 > strDbLog;
	strDbLog.Printf( "DB\t%s\t%s\t%d\t%s",
							::Dispatcher::ITIME()->GetTime().GetCSTR(),
							"SP_GS_GM_ACH_CLIENT_W",
							nResult,
							i_pQuery->GetLog().GetCSTR() );
	::Dispatcher::ICONSOLE()->WriteUnsafe( strDbLog.GetCSTR() );
}

} /* NoneResponser */		} /* GameServer */
