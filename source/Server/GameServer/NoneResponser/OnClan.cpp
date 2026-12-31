#include "StdAfx.h"

#include "./OnClan.h"

#include "../IPlayer.h"
#include "../Query.h"
#include "../Clan.h"
#include "../Player/Memento.h"
#include "../Player/Clan/Cast.h"

#include "../../Dispatcher/ITime.h"
#include "../../Dispatcher/IConsole.h"

namespace GameServer {		namespace NoneResponser {

OnClan::OnClan()
{
}

OnClan::~OnClan()
{
}

// ---------------------------------------------------------------------------
//  Reads @o_sp_rtn and, when it is 0, the rows. The raw string is copied into
//  a buffer of our own before it is parsed, the way OnAchievement does it,
//  because STRING is String<256> and a member list is longer than that.
// ---------------------------------------------------------------------------
int
OnClan::readRows( IQUERY * i_pQuery, const char * i_strSp, char * o_szRows, size_t i_nSize )
{
	INT nResult				= -99;

	if( o_szRows == NULL || i_nSize == 0 )
	{
		return -99;
	}
	o_szRows[ 0 ]			= 0;

	try
	{
		nResult				= IQUERY::IRESPONSER()->ReadInt( i_pQuery, STRING( "@o_sp_rtn" ) );
		if( nResult == 0 )
		{
			const char * pRows = IQUERY::IRESPONSER()->ReadRawString( i_pQuery, STRING( "@o_result_str" ) );
			if( pRows != NULL )
			{
				strncpy_s( o_szRows, i_nSize, pRows, i_nSize - 1 );
			}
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
							i_strSp,
							nResult,
							i_pQuery->GetLog().GetCSTR() );
	::Dispatcher::ICONSOLE()->WriteUnsafe( strDbLog.GetCSTR() );

	return nResult;
}

// ---------------------------------------------------------------------------
//  Splits one row on '|' in place and ends it at the CR. Returns the number of
//  fields. A row with fewer fields than the caller needs is the caller's to
//  drop; nothing here reads past the terminator.
// ---------------------------------------------------------------------------
int
OnClan::splitRow( char * i_pRow, char ** o_apField, int i_nMax )
{
	int nField				= 0;

	if( i_pRow == NULL || o_apField == NULL || i_nMax <= 0 )
	{
		return 0;
	}

	o_apField[ nField ++ ]	= i_pRow;
	for( char * p = i_pRow; * p != 0; ++ p )
	{
		if( * p == '|' )
		{
			* p				= 0;
			if( nField >= i_nMax )
			{
				break;
			}
			o_apField[ nField ++ ] = p + 1;
		}
		else if( * p == '\r' || * p == '\n' )
		{
			* p				= 0;
			break;
		}
	}
	return nField;
}

// ---------------------------------------------------------------------------
//  REQ_CLAN_MEMBER_READ, asked for by OnInfo once the clan row is in.
// ---------------------------------------------------------------------------
void
OnClan::requestMembers( IQUERY * i_pQuery, const char * i_strUserNo, IPlayer * i_pPlayer )
{
	typedef					Query::Result
							RESULT;

	INT nInt				= -99;

	try
	{
		IQUERY * pQuery			= IQUERY::IFACTORY()->Create( RESULT::E_CODE::REQ_CLAN_MEMBER_READ );

		pQuery->GetLog().Printf( "%s\r\n", i_strUserNo );

		IQUERY::IBUILDER()->Build( pQuery, STRING( "SP_GS_CLAN_MEMBER_R" ) );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@i_user_no" ), STRING( i_strUserNo ), TRUE, 20 );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_result_str" ), STRING( "" ), FALSE, 8000 );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_sp_rtn" ), nInt, FALSE );

		IQUERY::IREQUESTER()->Regist( pQuery, i_pPlayer );
	}
	catch( ... )
	{
	}
}

// ---------------------------------------------------------------------------
//  REQ_CLAN_INFO_READ -> SP_GS_CLAN_INFO_R
//
//  One row, twelve fields:
//    clan_no|name|leader_no|leader_nick|notice|members|win|lose|
//    emblem_back|emblem|emblem_back_id|emblem_id
//
//  The record is placed with Load, which keeps the database's clan number and
//  starts the member list empty: the member read that follows fills it, so a
//  member who left since the last read does not linger.
//
//  A player in no clan gets the page sent anyway, with the store as it is.
//  The client draws an empty 540 as "Not in Clan"; sending nothing would leave
//  the page waiting, and a hang is worse than an empty page.
// ---------------------------------------------------------------------------
void
OnClan::OnInfo( IQUERY * i_pQuery )
{
	typedef					Query::Result
							RESULT;

	Assert( i_pQuery->GetCode() == RESULT::E_CODE::REQ_CLAN_INFO_READ );

	IPlayer::IContainer::USERNO strUserNo;
	char szRows[ 2048 ];
	char * apField[ 16 ];

	const int nResult		= readRows( i_pQuery, "SP_GS_CLAN_INFO_R", szRows, sizeof( szRows ) );

	try
	{
		strUserNo			= IPlayer::IContainer::USERNO( IQUERY::IRESPONSER()->ReadString( i_pQuery, STRING( "@i_user_no" ) ).GetCSTR() );
	}
	catch( ... )
	{
	}

	IPlayer *				pPlayer = IPlayer::ICONTAINER()->FindUserNo( strUserNo );

	if( nResult == 0 && splitRow( szRows, apField, 16 ) >= 12 )
	{
		::GameServer::Clan::RECORD stRecord;

		stRecord.dwId			= static_cast< unsigned int >( atoi( apField[ 0 ] ) );
		stRecord.strName		= apField[ 1 ];
		stRecord.strOwnerUserNo	= apField[ 2 ];
		stRecord.strOwner		= apField[ 3 ];
		stRecord.strMsg			= apField[ 4 ];
		stRecord.dwWin			= static_cast< unsigned int >( atoi( apField[ 6 ] ) );
		stRecord.dwLose			= static_cast< unsigned int >( atoi( apField[ 7 ] ) );
		stRecord.dwEmblemBack	= static_cast< unsigned int >( atoi( apField[ 8 ] ) );
		stRecord.dwEmblem		= static_cast< unsigned int >( atoi( apField[ 9 ] ) );
		stRecord.dwEmblemBackId	= static_cast< unsigned int >( atoi( apField[ 10 ] ) );
		stRecord.dwEmblemId		= static_cast< unsigned int >( atoi( apField[ 11 ] ) );

		::GameServer::Clan::REGISTRY()->Load( stRecord );
	}

	if( pPlayer == NULL )
	{
		return;
	}

	if( nResult != 0 )
	{
		::GameServer::Player::Clan::CastPage( pPlayer );
		return;
	}

	requestMembers( i_pQuery, strUserNo.GetCSTR(), pPlayer );
}

// ---------------------------------------------------------------------------
//  REQ_CLAN_MEMBER_READ -> SP_GS_CLAN_MEMBER_R
//
//  One row per member, owner first: user_no|nick|rank|win|lose. The nick is
//  what 541 carries; user_no is there for the store's index, which is keyed by
//  account rather than by name.
// ---------------------------------------------------------------------------
void
OnClan::OnMember( IQUERY * i_pQuery )
{
	typedef					Query::Result
							RESULT;

	Assert( i_pQuery->GetCode() == RESULT::E_CODE::REQ_CLAN_MEMBER_READ );

	IPlayer::IContainer::USERNO strUserNo;
	char szRows[ 8192 ];

	const int nResult		= readRows( i_pQuery, "SP_GS_CLAN_MEMBER_R", szRows, sizeof( szRows ) );

	try
	{
		strUserNo			= IPlayer::IContainer::USERNO( IQUERY::IRESPONSER()->ReadString( i_pQuery, STRING( "@i_user_no" ) ).GetCSTR() );
	}
	catch( ... )
	{
	}

	IPlayer *				pPlayer = IPlayer::ICONTAINER()->FindUserNo( strUserNo );

	if( nResult == 0 )
	{
		::GameServer::Clan::RECORD * pClan = ::GameServer::Clan::REGISTRY()->FindByUser( std::string( strUserNo.GetCSTR() ) );
		if( pClan != NULL )
		{
			const std::string strName( pClan->strName );

			for( char * p = szRows; * p != 0; )
			{
				char * apField[ 8 ];
				if( splitRow( p, apField, 8 ) >= 5 )
				{
					::GameServer::Clan::MEMBER stMember;
					stMember.strUserNo	= apField[ 0 ];
					stMember.strNick	= apField[ 1 ];
					stMember.dwGrade	= static_cast< unsigned int >( atoi( apField[ 2 ] ) );
					stMember.dwWin		= static_cast< unsigned int >( atoi( apField[ 3 ] ) );
					stMember.dwLose		= static_cast< unsigned int >( atoi( apField[ 4 ] ) );

					::GameServer::Clan::REGISTRY()->AddMember( strName.c_str(), stMember );
				}

				p				+= strlen( p ) + 1;
			}
		}
	}

	if( pPlayer != NULL )
	{
		::GameServer::Player::Clan::CastPage( pPlayer );
	}
}

// ---------------------------------------------------------------------------
//  REQ_CLAN_CREATE -> SP_GS_CLAN_C, and REQ_CLAN_JOIN -> SP_GS_CLAN_JOIN.
//
//  Both take the clan number the procedure gave the row. The store already
//  holds the record from the handler that issued the query, so the number is
//  the one thing the answer adds.
// ---------------------------------------------------------------------------
void
OnClan::OnCreate( IQUERY * i_pQuery )
{
	typedef					Query::Result
							RESULT;

	Assert( i_pQuery->GetCode() == RESULT::E_CODE::REQ_CLAN_CREATE );

	INT nResult				= -99;
	INT nClanNo				= 0;
	IPlayer::IContainer::USERNO strUserNo;

	try
	{
		strUserNo			= IPlayer::IContainer::USERNO( IQUERY::IRESPONSER()->ReadString( i_pQuery, STRING( "@i_user_no" ) ).GetCSTR() );
		nResult				= IQUERY::IRESPONSER()->ReadInt( i_pQuery, STRING( "@o_sp_rtn" ) );
		if( nResult == 0 )
		{
			nClanNo			= IQUERY::IRESPONSER()->ReadInt( i_pQuery, STRING( "@o_clan_no" ) );
		}
	}
	catch( ... )
	{
		nResult				= -99;
	}

	String< 1024 > strDbLog;
	strDbLog.Printf( "DB\t%s\t%s\t%d\t%s",
							::Dispatcher::ITIME()->GetTime().GetCSTR(),
							"SP_GS_CLAN_C",
							nResult,
							i_pQuery->GetLog().GetCSTR() );
	::Dispatcher::ICONSOLE()->WriteUnsafe( strDbLog.GetCSTR() );

	if( nResult != 0 || nClanNo <= 0 )
	{
		return;
	}

	::GameServer::Clan::RECORD * pClan = ::GameServer::Clan::REGISTRY()->FindByUser( std::string( strUserNo.GetCSTR() ) );
	if( pClan != NULL )
	{
		pClan->dwId			= static_cast< unsigned int >( nClanNo );
	}
}

void
OnClan::OnJoin( IQUERY * i_pQuery )
{
	typedef					Query::Result
							RESULT;

	Assert( i_pQuery->GetCode() == RESULT::E_CODE::REQ_CLAN_JOIN );

	INT nResult				= -99;
	INT nClanNo				= 0;
	IPlayer::IContainer::USERNO strUserNo;

	try
	{
		strUserNo			= IPlayer::IContainer::USERNO( IQUERY::IRESPONSER()->ReadString( i_pQuery, STRING( "@i_user_no" ) ).GetCSTR() );
		nResult				= IQUERY::IRESPONSER()->ReadInt( i_pQuery, STRING( "@o_sp_rtn" ) );
		if( nResult == 0 )
		{
			nClanNo			= IQUERY::IRESPONSER()->ReadInt( i_pQuery, STRING( "@o_clan_no" ) );
		}
	}
	catch( ... )
	{
		nResult				= -99;
	}

	String< 1024 > strDbLog;
	strDbLog.Printf( "DB\t%s\t%s\t%d\t%s",
							::Dispatcher::ITIME()->GetTime().GetCSTR(),
							"SP_GS_CLAN_JOIN",
							nResult,
							i_pQuery->GetLog().GetCSTR() );
	::Dispatcher::ICONSOLE()->WriteUnsafe( strDbLog.GetCSTR() );

	if( nResult != 0 || nClanNo <= 0 )
	{
		return;
	}

	::GameServer::Clan::RECORD * pClan = ::GameServer::Clan::REGISTRY()->FindByUser( std::string( strUserNo.GetCSTR() ) );
	if( pClan != NULL )
	{
		pClan->dwId			= static_cast< unsigned int >( nClanNo );
	}
}

// ---------------------------------------------------------------------------
//  The writes whose answer is only a return code: leave, kick, mark and name.
//  The store was already changed by the handler that issued the query, and the
//  procedure is what makes the change survive a restart. A failure is logged
//  and nothing else: the client has already been answered.
// ---------------------------------------------------------------------------
void
OnClan::OnLeave( IQUERY * i_pQuery )
{
	typedef					Query::Result
							RESULT;

	Assert( i_pQuery->GetCode() == RESULT::E_CODE::REQ_CLAN_LEAVE );

	INT nResult				= -99;
	INT nDisbanded			= 0;

	try
	{
		nResult				= IQUERY::IRESPONSER()->ReadInt( i_pQuery, STRING( "@o_sp_rtn" ) );
		if( nResult == 0 )
		{
			nDisbanded		= IQUERY::IRESPONSER()->ReadInt( i_pQuery, STRING( "@o_disbanded" ) );
		}
	}
	catch( ... )
	{
		nResult				= -99;
	}

	String< 1024 > strDbLog;
	strDbLog.Printf( "DB\t%s\t%s\t%d\tdisbanded=%d\t%s",
							::Dispatcher::ITIME()->GetTime().GetCSTR(),
							"SP_GS_CLAN_LEAVE",
							nResult,
							nDisbanded,
							i_pQuery->GetLog().GetCSTR() );
	::Dispatcher::ICONSOLE()->WriteUnsafe( strDbLog.GetCSTR() );
}

void
OnClan::OnKick( IQUERY * i_pQuery )
{
	typedef					Query::Result
							RESULT;

	Assert( i_pQuery->GetCode() == RESULT::E_CODE::REQ_CLAN_KICK );

	INT nResult				= -99;

	try
	{
		nResult				= IQUERY::IRESPONSER()->ReadInt( i_pQuery, STRING( "@o_sp_rtn" ) );
	}
	catch( ... )
	{
		nResult				= -99;
	}

	String< 1024 > strDbLog;
	strDbLog.Printf( "DB\t%s\t%s\t%d\t%s",
							::Dispatcher::ITIME()->GetTime().GetCSTR(),
							"SP_GS_CLAN_KICK_U",
							nResult,
							i_pQuery->GetLog().GetCSTR() );
	::Dispatcher::ICONSOLE()->WriteUnsafe( strDbLog.GetCSTR() );
}

void
OnClan::OnMark( IQUERY * i_pQuery )
{
	typedef					Query::Result
							RESULT;

	Assert( i_pQuery->GetCode() == RESULT::E_CODE::REQ_CLAN_MARK );

	INT nResult				= -99;

	try
	{
		nResult				= IQUERY::IRESPONSER()->ReadInt( i_pQuery, STRING( "@o_sp_rtn" ) );
	}
	catch( ... )
	{
		nResult				= -99;
	}

	String< 1024 > strDbLog;
	strDbLog.Printf( "DB\t%s\t%s\t%d\t%s",
							::Dispatcher::ITIME()->GetTime().GetCSTR(),
							"SP_GS_CLAN_MARK_U",
							nResult,
							i_pQuery->GetLog().GetCSTR() );
	::Dispatcher::ICONSOLE()->WriteUnsafe( strDbLog.GetCSTR() );
}

void
OnClan::OnName( IQUERY * i_pQuery )
{
	typedef					Query::Result
							RESULT;

	Assert( i_pQuery->GetCode() == RESULT::E_CODE::REQ_CLAN_NAME );

	INT nResult				= -99;

	try
	{
		nResult				= IQUERY::IRESPONSER()->ReadInt( i_pQuery, STRING( "@o_sp_rtn" ) );
	}
	catch( ... )
	{
		nResult				= -99;
	}

	String< 1024 > strDbLog;
	strDbLog.Printf( "DB\t%s\t%s\t%d\t%s",
							::Dispatcher::ITIME()->GetTime().GetCSTR(),
							"SP_GS_CLAN_NAME_U",
							nResult,
							i_pQuery->GetLog().GetCSTR() );
	::Dispatcher::ICONSOLE()->WriteUnsafe( strDbLog.GetCSTR() );
}

// ---------------------------------------------------------------------------
//  REQ_CLAN_SEARCH -> SP_GS_CLAN_SEARCH_R
//
//  One row: clan_no|name|leader_nick|members. The row is answered with 585.
//  The player who asked comes back with the query's own @i_user_no, which is
//  why the procedure takes it even though it does not use it.
// ---------------------------------------------------------------------------
void
OnClan::OnSearch( IQUERY * i_pQuery )
{
	typedef					Query::Result
							RESULT;

	Assert( i_pQuery->GetCode() == RESULT::E_CODE::REQ_CLAN_SEARCH );

	IPlayer::IContainer::USERNO strUserNo;
	char szRows[ 2048 ];
	char * apField[ 8 ];

	const int nResult		= readRows( i_pQuery, "SP_GS_CLAN_SEARCH_R", szRows, sizeof( szRows ) );

	try
	{
		strUserNo			= IPlayer::IContainer::USERNO( IQUERY::IRESPONSER()->ReadString( i_pQuery, STRING( "@i_user_no" ) ).GetCSTR() );
	}
	catch( ... )
	{
	}

	IPlayer *				pPlayer = IPlayer::ICONTAINER()->FindUserNo( strUserNo );
	if( pPlayer == NULL )
	{
		return;
	}

	if( nResult != 0 || splitRow( szRows, apField, 8 ) < 4 )
	{
		::GameServer::Player::Clan::CastSearchResult( pPlayer, NULL, 0 );
		return;
	}

	::GameServer::Clan::RECORD stRecord;
	stRecord.dwId			= static_cast< unsigned int >( atoi( apField[ 0 ] ) );
	stRecord.strName		= apField[ 1 ];
	stRecord.strOwner		= apField[ 2 ];

	::GameServer::Player::Clan::CastSearchResult( pPlayer, & stRecord, static_cast< unsigned int >( atoi( apField[ 3 ] ) ) );
}

} /* NoneResponser */		} /* GameServer */
