#pragma once

// The query factory lives in GameServer/Query.h. This header uses IQUERY and
// the RESULT::E_CODE::REQ_QUEST_* codes, so it has to carry the include
// itself: Logined.cpp and Quest.cpp include it before anything else, and
// without this they see IQUERY as an undeclared identifier (C2065).
#include "../../../Query.h"

//
// QuestStore - the database half of the missions.
//
// QuestMgr owns the rules and stays pure: no engine types, no query objects, so
// the standalone test still compiles it on its own. It calls QuestMgr::Touch()
// after every change, and Touch() calls whatever was installed here. A build
// that never installs anything - the test - has a no-op hook.
//
//   Install()  once, before the first login: connects the hook
//   Request()  at login: read the board back           SP_GS_QUEST_R
//   Save()     after every change: replace the board   SP_GS_QUEST_W
//              and, when a mission settled or was claimed, pay its reward in
//              the same call: the board and the money commit together.
//
// Two rules the procedures cannot enforce themselves:
//
//   A board that was never read is never written. If the read fails or has not
//   come back yet, the in-memory board is empty, and writing it would erase
//   what the player actually has. That is the same rule the achievements use
//   (Stock::m_bAchLoaded), and it is why IsLoaded() gates Save().
//
//   A reward is paid into GM_RESULT, never into the in-memory total alone. The
//   total is rebuilt from the database at the next login (Logined::setUserResult),
//   so money added only in memory is money the player loses by logging out.
//   And it is paid by the same statement that marks the mission done, so a
//   crash cannot leave a mission that is still owed but already paid, which the
//   next settle would pay a second time.
//
#include "./QuestMgr.h"
#include "../../../../Dispatcher/IQuery.h"
#include "../../../../Dispatcher/IConsole.h"
#include "../../../../Dispatcher/ITime.h"
#include "../../../IPlayer.h"
#include "../../../Player/IResult.h"
#include "../../../Query.h"
#include "../../Memento.h"

namespace GameServer {		namespace Player {			namespace State {
namespace Login {			namespace QuestStore {

// Every handler class in this server carries its own typedef of the
// dispatcher's query interface (see NoneResponser/OnClan.h:25). This
// namespace needs one too: the functions below call IQUERY::IFACTORY() at
// namespace scope, where no class-scope typedef is in sight.
typedef ::Dispatcher::IQuery
						IQUERY;

//
// The players whose board came back from the database. Small and fixed, the
// same shape QuestMgr uses for its own table: this is a session-scoped fact,
// not a record.
//
enum						{ s_nMaxLoaded = 256 };

inline char *				LoadedUser( int i_nIndex )
{
	static char				s_aLoaded[ s_nMaxLoaded ][ 21 ];
	return					s_aLoaded[ i_nIndex ];
}

inline bool					IsLoaded( const char * i_szUserNo )
{
	if( i_szUserNo == NULL )
	{
		return false;
	}
	for( int i = 0; i < s_nMaxLoaded; i++ )
	{
		const char *		p = LoadedUser( i );
		if( p[ 0 ] != '\0' && strcmp( p, i_szUserNo ) == 0 )
		{
			return true;
		}
	}
	return false;
}

inline void					SetLoaded( const char * i_szUserNo )
{
	if( i_szUserNo == NULL || IsLoaded( i_szUserNo ) )
	{
		return;
	}
	for( int i = 0; i < s_nMaxLoaded; i++ )
	{
		char *			p = LoadedUser( i );
		if( p[ 0 ] == '\0' )
		{
			int				n = 0;
			for( ; i_szUserNo[ n ] != '\0' && n < 20; n++ )
			{
				p[ n ]	= i_szUserNo[ n ];
			}
			p[ n ]		= '\0';
			return;
		}
	}
}

inline void					ClearLoaded()
{
	for( int i = 0; i < s_nMaxLoaded; i++ )
	{
		LoadedUser( i )[ 0 ] = '\0';
	}
}

inline void					Save( const Quest::User & i_stUser, int i_nPay );

//
// Called once, from the login that first needs the store. Installing the hook
// twice is harmless: it is the same function.
//
inline void					Install()
{
	QuestMgr::SaveHook()	= & QuestStore::Save;
}

// ---------------------------------------------------------------------------
//  SP_GS_QUEST_W - replace the whole board.
//
//  All four slots go in one call, so a write cannot leave half a board behind.
//  An empty slot is passed as quest_id 0 and the procedure does not store it.
// ---------------------------------------------------------------------------
inline void
Save( const Quest::User & i_stUser, int i_nPay )
{
	typedef					::GameServer::Query::Result
							RESULT;

	if( i_stUser.szUserNo[ 0 ] == '\0' )
	{
		return;
	}
	if( IsLoaded( i_stUser.szUserNo ) == false )
	{
		// Never write a board that was not read: see the note at the top.
		return;
	}

	INT nInt				= -99;

	try
	{
		IQUERY * pQuery		= IQUERY::IFACTORY()->Create( RESULT::E_CODE::REQ_QUEST_WRITE );

		STRING strLog;
		strLog.Printf( "%s\t%d\tpay=%d\r\n", i_stUser.szUserNo, i_stUser.nDay, i_nPay );
		pQuery->GetLog().Printf( "%s", strLog.GetCSTR() );

		IQUERY::IBUILDER()->Build( pQuery, STRING( "SP_GS_QUEST_W" ) );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@i_user_no" ), STRING( i_stUser.szUserNo ), TRUE, 20 );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@i_day" ), i_stUser.nDay, TRUE );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@i_pay" ), static_cast< __int64 >( i_nPay ), TRUE );

		for( int s = 0; s < Quest::s_nMaxSlots; s++ )
		{
			const Quest::Slot & stSlot = i_stUser.aSlot[ s ];
			STRING strName;
			strName.Printf( "@i_q%d", s );
			IQUERY::IBUILDER()->Build( pQuery, strName, stSlot.nQuestId, TRUE );

			strName.Printf( "@i_sid%d", s );
			IQUERY::IBUILDER()->Build( pQuery, strName, stSlot.nSlotId, TRUE );

			strName.Printf( "@i_cat%d", s );
			IQUERY::IBUILDER()->Build( pQuery, strName, stSlot.nCategory, TRUE );

			strName.Printf( "@i_cur%d", s );
			IQUERY::IBUILDER()->Build( pQuery, strName, stSlot.nCurrent, TRUE );

			strName.Printf( "@i_tgt%d", s );
			IQUERY::IBUILDER()->Build( pQuery, strName, stSlot.nTarget, TRUE );

			strName.Printf( "@i_st%d", s );
			IQUERY::IBUILDER()->Build( pQuery, strName, stSlot.nState, TRUE );

			strName.Printf( "@i_rew%d", s );
			IQUERY::IBUILDER()->Build( pQuery, strName, stSlot.nReward, TRUE );
		}

		// The finished list as "401100,401108," - the procedure splits it and
		// ignores empty fields, so the trailing comma is harmless.
		char szDone[ 1000 ];
		int nLen				= 0;
		szDone[ 0 ]				= '\0';
		for( int i = 0; i < i_stUser.nDoneCount && i < Quest::s_nMaxDone; i++ )
		{
			if( nLen + 12 >= static_cast< int >( sizeof( szDone ) ) )
			{
				break;
			}
			int nWritten		= 0;
			if( nLen == 0 )
			{
				nWritten		= _snprintf_s( szDone, sizeof( szDone ), _TRUNCATE, "%d", i_stUser.aDone[ i ] );
			}
			else
			{
				nWritten		= _snprintf_s( szDone + nLen, sizeof( szDone ) - nLen, _TRUNCATE,
											  ",%d", i_stUser.aDone[ i ] );
			}
			if( nWritten <= 0 )
			{
				break;
			}
			nLen			   += nWritten;
		}

		IQUERY::IBUILDER()->Build( pQuery, STRING( "@i_done" ), STRING( szDone ), TRUE, static_cast< INT >( strlen( szDone ) ) + 1 );

		INT64 nBalance			= 0;
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_user_money" ), nBalance, FALSE );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_sp_rtn" ), nInt, FALSE );

		IQUERY::IREQUESTER()->Regist( pQuery );
	}
	catch( _com_error & e )
	{
		::_bstr_t clsSource( e.Source() );
		::_bstr_t clsDetail( e.Description() );

		STRING strSource;
		STRING strDetail;
		strSource.Printf( "Dev\t[REQ_ERR] Source: %s\r\n", static_cast< CHAR * >( clsSource ) );
		strDetail.Printf( "Dev\t[REQ_ERR] Detail: %s\r\n", static_cast< CHAR * >( clsDetail ) );

		::Dispatcher::ICONSOLE()->Write( strSource );
		::Dispatcher::ICONSOLE()->Write( strDetail );
	}
	catch( ... )
	{
	}
}

// ---------------------------------------------------------------------------
//  SP_GS_QUEST_R - what the login asks for.
//  Registered to the player, so the answer lands in Player::Provider::OnResponse
//  whatever screen the player is on by then.
// ---------------------------------------------------------------------------
inline void
Request( IPlayer * i_pPlayer )
{
	typedef					::GameServer::Query::Result
							RESULT;

	if( i_pPlayer == NULL )
	{
		return;
	}

	Memento * pMemento		= i_pPlayer->GetMemento();
	if( pMemento == NULL )
	{
		return;
	}

	Install();

	const char * pUserNo	= pMemento->GetUserNo().GetCSTR();
	INT nInt				= -99;

	try
	{
		IQUERY * pQuery		= IQUERY::IFACTORY()->Create( RESULT::E_CODE::REQ_QUEST_READ );
		pQuery->GetLog().Printf( "%s\r\n", pUserNo );

		IQUERY::IBUILDER()->Build( pQuery, STRING( "SP_GS_QUEST_R" ) );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@i_user_no" ), STRING( pUserNo ), TRUE, 20 );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_result_str" ), STRING( "" ), FALSE, 2000 );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_sp_rtn" ), nInt, FALSE );

		IQUERY::IREQUESTER()->Regist( pQuery, i_pPlayer );
	}
	catch( _com_error & e )
	{
		::_bstr_t clsSource( e.Source() );
		::_bstr_t clsDetail( e.Description() );

		STRING strSource;
		STRING strDetail;
		strSource.Printf( "Dev\t[REQ_ERR] Source: %s\r\n", static_cast< CHAR * >( clsSource ) );
		strDetail.Printf( "Dev\t[REQ_ERR] Detail: %s\r\n", static_cast< CHAR * >( clsDetail ) );

		::Dispatcher::ICONSOLE()->Write( strSource );
		::Dispatcher::ICONSOLE()->Write( strDetail );
	}
	catch( ... )
	{
	}
}

// ---------------------------------------------------------------------------
//  The answer to Request(): "day\rS|slot|quest|slotid|category|current|target|
//  state|reward\rD|quest_id\r". Anything that does not parse is skipped rather
//  than zeroed, and the board is only marked loaded when the read succeeded.
// ---------------------------------------------------------------------------
inline void
OnLoaded( IQUERY * i_pQuery )
{
	typedef					::GameServer::Query::Result
							RESULT;
	typedef					String< ::LogicObject::Player::Type::s_nUserNo >
							USERNO;

	Assert( i_pQuery->GetCode() == RESULT::E_CODE::REQ_QUEST_READ );

	INT nResult				= -99;
	USERNO strUserNo;
	const char * pRows		= NULL;

	char szRows[ 2048 ];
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
						"SP_GS_QUEST_R",
						nResult,
						i_pQuery->GetLog().GetCSTR() );
	::Dispatcher::ICONSOLE()->WriteUnsafe( strDbLog.GetCSTR() );

	if( nResult != 0 )
	{
		// No rows means the player's board stays empty for this session and
		// nothing is written back over what the database holds.
		return;
	}

	if( pRows != NULL )
	{
		strncpy_s( szRows, sizeof( szRows ), pRows, sizeof( szRows ) - 1 );
	}

	Quest::User * pUser		= QuestMgr::FindOrCreate( strUserNo.GetCSTR() );
	if( pUser == NULL )
	{
		return;
	}

	// Start from an empty board and fill what the rows say: the entry may have
	// been made a moment ago by a panel request, and half of it must not
	// survive the read.
	Quest::Clear( * pUser );
	pUser->nDay				= 0;
	pUser->nSlotCount		= 0;
	pUser->nDoneCount		= 0;

	char * p				= szRows;
	bool bFirst				= true;

	while( * p != '\0' )
	{
		char * pRow			= p;
		char * pEnd			= strchr( p, '\r' );
		int nLen			= ( pEnd != NULL ) ? static_cast< int >( pEnd - p ) : static_cast< int >( strlen( p ) );

		if( nLen > 0 )
		{
			if( bFirst )
			{
				// The first line is the day the board was last written for.
				pUser->nDay	= atoi( pRow );
				bFirst		= false;
			}
			else if( pRow[ 0 ] == 'S' && nLen > 2 )
			{
				int aField[ 8 ];
				int nField	= 0;
				const char * pF = pRow + 2;
				while( nField < 8 && pF != NULL && * pF != '\0' )
				{
					aField[ nField++ ] = atoi( pF );
					const char * pBar = strchr( pF, '|' );
					if( pBar == NULL || ( pEnd != NULL && pBar > pEnd ) )
					{
						break;
					}
					pF		= pBar + 1;
				}

				int nSlot	= aField[ 0 ];
				if( nField >= 8 && nSlot >= 0 && nSlot < Quest::s_nMaxSlots )
				{
					Quest::Slot & stSlot	= pUser->aSlot[ nSlot ];
					stSlot.nQuestId			= aField[ 1 ];
					stSlot.nSlotId			= aField[ 2 ];
					stSlot.nCategory		= aField[ 3 ];
					stSlot.nCurrent			= aField[ 4 ];
					stSlot.nTarget			= aField[ 5 ];
					stSlot.nState			= aField[ 6 ];
					stSlot.nReward			= aField[ 7 ];
					pUser->nSlotCount++;
				}
			}
			else if( pRow[ 0 ] == 'D' && nLen > 2 )
			{
				int nId		= atoi( pRow + 2 );
				if( nId > 0 && pUser->nDoneCount < Quest::s_nMaxDone )
				{
					pUser->aDone[ pUser->nDoneCount++ ] = nId;
				}
			}
		}

		p					= ( pEnd != NULL ) ? pEnd + 1 : NULL;
		if( p == NULL )
		{
			break;
		}
	}

	SetLoaded( strUserNo.GetCSTR() );

	STRING strLog;
	strLog.Printf( "Quest\tload user=%s day=%d slots=%d done=%d\r\n",
				   strUserNo.GetCSTR(), pUser->nDay, pUser->nSlotCount, pUser->nDoneCount );
	::Dispatcher::ICONSOLE()->Write( strLog );
}

// ---------------------------------------------------------------------------
//  The answer to Save(). The board is already in the database or it is not, and
//  either way there is nothing to send to the player: this line is for the run's
//  log, so a mission that did not persist can be seen failing rather than
//  guessed at.
// ---------------------------------------------------------------------------
inline void
OnSaved( IQUERY * i_pQuery )
{
	typedef					::GameServer::Query::Result
							RESULT;

	typedef					String< ::LogicObject::Player::Type::s_nUserNo >
							USERNO;

	Assert( i_pQuery->GetCode() == RESULT::E_CODE::REQ_QUEST_WRITE );

	INT nResult				= -99;
	INT nPay				= 0;
	LONGLONG llMoney		= 0;
	USERNO strUserNo;

	try
	{
		strUserNo			= USERNO( IQUERY::IRESPONSER()->ReadString( i_pQuery, STRING( "@i_user_no" ) ).GetCSTR() );
		nPay				= IQUERY::IRESPONSER()->ReadInt( i_pQuery, STRING( "@i_pay" ) );
		llMoney				= IQUERY::IRESPONSER()->ReadInt64( i_pQuery, STRING( "@o_user_money" ) );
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
						"SP_GS_QUEST_W",
						nResult,
						i_pQuery->GetLog().GetCSTR() );
	::Dispatcher::ICONSOLE()->WriteUnsafe( strDbLog.GetCSTR() );

	if( nResult != 0 || nPay == 0 )
	{
		return;
	}

	//
	// This write paid a reward, and the row it paid into has just told us the
	// balance. The total on screen takes that number, so the two cannot drift.
	//
	IPlayer * pPlayer		= IPlayer::ICONTAINER()->FindUserNo( strUserNo );
	if( pPlayer == NULL )
	{
		return;
	}

	pPlayer->GetResult()->GetTotalResult()->m_llMoney = llMoney;

	STRING strLog;
	strLog.Printf( "Quest\tpaid user=%s reward=%d money=%I64d\r\n", strUserNo.GetCSTR(), nPay, llMoney );
	::Dispatcher::ICONSOLE()->Write( strLog );
}

} /* QuestStore */			} /* Login */				} /* State */
} /* Player */				} /* GameServer */
