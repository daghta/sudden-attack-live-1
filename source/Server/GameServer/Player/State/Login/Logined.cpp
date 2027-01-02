#include "StdAfx.h"

#include "./Logined.h"
#include "./QuestStore.h"
#include "./Closing.h"
#include "./Ready.h"
#include "../Fin.h"
#include "../../Memento.h"
#include "../../../Query.h"
#include "../../../ICaster.h"
#include "../../../IChannel.h"
#include "../../../IServer.h"
#include "../../../Player/IResult.h"
#include "../../../Server/IRank.h"
#include "../../../../Share/Packet/Builder.h"
#include "../../../../Share/Packet/Login.h"
#include "../../../../Share/Packet/Service/Channel.h"
#include "../../../../Dispatcher/IQuery.h"
#include "../../../../Dispatcher/IConsole.h"
#include "../../../../Dispatcher/ITime.h"

namespace GameServer {		namespace Player {			namespace State {
namespace Login {

Logined::Logined()
{
	this->install();
}

Logined::~Logined()
{
	this->uninstall();
}

CBOOL
Logined::OnPacket( Memento * i_pMemento, PACKET * i_pPacket )
{
//	i_pMemento->SetState( CLOSING() );
	return TRUE;
}

void
Logined::OnClose( Memento * i_pMemento )
{
	i_pMemento->GetPlayer()->LogoutProcess();
	i_pMemento->SetState( FIN() );
}

void
Logined::OnResponse( Memento * i_pMemento, IQUERY * i_pQuery )
{
	typedef					Query::Result
							RESULT;
	Assert( i_pQuery->GetCode() == RESULT::E_CODE::REQ_READ );

	typedef					::Packet::Login::SN_GameResultFail
							SN_FAIL;

	INT nResult				= -99;
	STRING strUser;
	try
	{
		strUser				= IQUERY::IRESPONSER()->ReadString( i_pQuery, STRING( "@i_user_no" ) );
		nResult				= IQUERY::IRESPONSER()->ReadInt( i_pQuery, STRING( "@o_sp_rtn" ) ); 
	}
	catch(_com_error &e)
	{
		::_bstr_t clsSource( e.Source() );
		::_bstr_t clsDetail( e.Description() );

		STRING strSource;
		STRING strDetail;
		strSource.Printf( "Dev\t[RESP_ERR] Source: %s\r\n", static_cast<CHAR *>( clsSource ) );
		strDetail.Printf( "Dev\t[RESP_ERR] Detail: %s\r\n", static_cast<CHAR *>( clsDetail ) );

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

	STRING strDbLog;
	strDbLog.Printf( "DB\t%s\t%s\t%d\t%s",
							::Dispatcher::ITIME()->GetTime().GetCSTR(),
							"SP_GS_GM_RESULT_R",
							nResult,
							i_pQuery->GetLog().GetCSTR() );
	::Dispatcher::ICONSOLE()->Write( strDbLog );

	SN_FAIL * pFail			= NULL;
	switch( nResult )
	{
	case 0 :
		break;

	case -1 :
		pFail		= ::Packet::Builder::Build<SN_FAIL>();
		pFail->m_byResult	= static_cast<BYTE>( SN_FAIL::E_RESULT::FAIL_DB1 );
		ICASTER()->Cast( i_pMemento->GetPlayer(), pFail );

		i_pMemento->SetState( CLOSING() );
		return;

	case -2:
		pFail		= ::Packet::Builder::Build<SN_FAIL>();
		pFail->m_byResult	= static_cast<BYTE>( SN_FAIL::E_RESULT::FAIL_DB2 );
		ICASTER()->Cast( i_pMemento->GetPlayer(), pFail );

		i_pMemento->SetState( CLOSING() );
		return;
	}

	this->setUserResult( i_pMemento, i_pQuery );
	this->castUserResult( i_pMemento );
	this->castChannel( i_pMemento );

	this->castRank( i_pMemento );

	i_pMemento->SetState( READY() );

	// The player is READY from here on, so the achievement blocks this asks
	// for are sent after the state change, never before it. The answer is
	// handled in NoneResponser::OnAchievement, which also sends 661..664.
	this->requestAchievement( i_pMemento );

	// The mission board, from the database. Asked here rather than when the
	// panel opens: the answer has to be in before the player can reach the
	// panel, and a board that was never read is never written back over what
	// the database holds (QuestStore::Save checks the same flag).
	QuestStore::Request( i_pMemento->GetPlayer() );

}

inline void
Logined::requestAchievement( Memento * i_pMemento )
{
	typedef					Query::Result
							RESULT;

	INT nInt				= -99;

	try
	{
		IQUERY * pQuery			= IQUERY::IFACTORY()->Create( RESULT::E_CODE::REQ_ACH_READ );

		pQuery->GetLog().Printf( "%s\r\n", i_pMemento->GetUserNo().GetCSTR() );

		IQUERY::IBUILDER()->Build( pQuery, STRING( "SP_GS_GM_ACH_CLIENT_R" ) );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@i_user_no" ), STRING( i_pMemento->GetUserNo().GetCSTR() ), TRUE, 20 );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_result_str" ), STRING( "" ), FALSE, 4000 );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_sp_rtn" ), nInt, FALSE );

		IQUERY::IREQUESTER()->Regist( pQuery, i_pMemento->GetPlayer() );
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

inline void
Logined::setUserResult( Memento * i_pMemento, IQUERY * i_pQuery )
{
	typedef					::LogicObject::Player::Result
							RESULT;

	RESULT * pResult		= i_pMemento->GetPlayer()->GetResult()->GetTotalResult();

	try
	{
		i_pMemento->GetStock().m_byGrade = IQUERY::IRESPONSER()->ReadInt( i_pQuery, STRING( "@o_level_no" ) );
		pResult->m_llExp		= IQUERY::IRESPONSER()->ReadInt( i_pQuery, STRING( "@o_user_exp" ) ); 
		pResult->m_llMoney		= IQUERY::IRESPONSER()->ReadInt( i_pQuery, STRING( "@o_user_money" ) ); 
		pResult->m_nKill		= IQUERY::IRESPONSER()->ReadInt( i_pQuery, STRING( "@o_kill_cnt" ) ); 
		pResult->m_nDeath		= IQUERY::IRESPONSER()->ReadInt( i_pQuery, STRING( "@o_death_cnt" ) ); 
		pResult->m_nHeadKill	= IQUERY::IRESPONSER()->ReadInt( i_pQuery, STRING( "@o_h_kill_cnt" ) ); 
		pResult->m_nHeadDead	= IQUERY::IRESPONSER()->ReadInt( i_pQuery, STRING( "@o_h_death_cnt" ) );
		pResult->m_nWin			= IQUERY::IRESPONSER()->ReadInt( i_pQuery, STRING( "@o_win_cnt" ) );
		pResult->m_nLose		= IQUERY::IRESPONSER()->ReadInt( i_pQuery, STRING( "@o_lose_cnt" ) );
		pResult->m_nDraw		= IQUERY::IRESPONSER()->ReadInt( i_pQuery, STRING( "@o_draw_cnt" ) );
		pResult->m_nMaxKill		= IQUERY::IRESPONSER()->ReadInt( i_pQuery, STRING( "@o_max_kill_cnt" ) );
		pResult->m_nMaxHeadKill	= IQUERY::IRESPONSER()->ReadInt( i_pQuery, STRING( "@o_max_h_kill_cnt" ) );
		pResult->m_nRank		= IQUERY::IRESPONSER()->ReadInt( i_pQuery, STRING( "@o_user_rank" ) );
	}
	catch(_com_error &e)
	{
		::_bstr_t clsSource( e.Source() );
		::_bstr_t clsDetail( e.Description() );

		STRING strSource;
		STRING strDetail;
		strSource.Printf( "Dev\t[RESP_ERR] Source: %s\r\n", static_cast<CHAR *>( clsSource ) );
		strDetail.Printf( "Dev\t[RESP_ERR] Detail: %s\r\n", static_cast<CHAR *>( clsDetail ) );

		::Dispatcher::ICONSOLE()->Write( strSource );
		::Dispatcher::ICONSOLE()->Write( strDetail );

//		nResult				= -99;
	}
	catch( ... )
	{
//		nResult				= -99;
	}

}

inline void
Logined::castChannel( Memento * i_pMemento )
{
	namespace				C = ::Packet::Service::Channel;

	C::SN_Info * pInfo		= ::Packet::Builder::Build<C::SN_Info>();
	pInfo->m_byChannelCount	= ISERVER()->GetChannelCount();
	ICASTER()->Cast( i_pMemento->GetPlayer(), pInfo );

	IChannel * pChannel		= ISERVER()->GetFirstChannel();
	while( pChannel != NULL )
	{
		C::SN_Enter * pNoti		= ::Packet::Builder::Build<C::SN_Enter>();
		pNoti->m_byIndex		= pChannel->GetIndex();
		pNoti->m_nMaxUser		= pChannel->GetMaxUser();
		pNoti->m_nCurrentUser	= pChannel->GetCurrentUser();

		// The deployed client reads a NUL-terminated name at +0xa.
		STRING strName;
		strName.Printf( "Channel %d", pChannel->GetIndex() + 1 );
		pNoti->SetName( strName.GetCSTR() );

		ICASTER()->Cast( i_pMemento->GetPlayer(), pNoti );
		
		pChannel				= ISERVER()->GetNextChannel();
	}
}

inline void
Logined::castUserResult( Memento * i_pMemento )
{
	typedef					::Packet::Login::SN_MyProperty
							SN_MYPROPERTY;
	typedef					::LogicObject::Player::Result
							RESULT;
	typedef					::LogicObject::Player::Type::E_TEAM
							E_TEAM;

	SN_MYPROPERTY * pNoti	= ::Packet::Builder::Build<SN_MYPROPERTY>();

	// The packet is a fixed-layout block with fields at the offsets the
	// deployed client reads. Everything is written explicitly, including the
	// gaps, so no stale bytes from the pool can reach the wire.
	::memset( pNoti, 0, sizeof( SN_MYPROPERTY ) );
	pNoti->SetLength( sizeof( SN_MYPROPERTY ) );
	pNoti->SetCommand( SN_MYPROPERTY::s_nCode );

	RESULT & stResult		= * i_pMemento->GetPlayer()->GetResult()->GetTotalResult();
	const ::LogicObject::Player::Stock & stStock = i_pMemento->GetStock();
	const ::LogicObject::Player::Character & stRed	= i_pMemento->GetCharacters()[ E_TEAM::RED ];
	const ::LogicObject::Player::Character & stBlue	= i_pMemento->GetCharacters()[ E_TEAM::BLUE ];

	pNoti->m_nModelA[ 0 ]	= stRed.m_nModel;
	pNoti->m_nModelA[ 1 ]	= stRed.m_nHeadSkin;
	pNoti->m_nModelA[ 2 ]	= stRed.m_nBodySkin;
	pNoti->m_nModelB[ 0 ]	= stBlue.m_nModel;
	pNoti->m_nModelB[ 1 ]	= stBlue.m_nHeadSkin;
	pNoti->m_nModelB[ 2 ]	= stBlue.m_nBodySkin;

	pNoti->m_byGrade		= stStock.m_byGrade;
	strncpy( pNoti->m_strNick, stStock.GetNick(), sizeof( pNoti->m_strNick ) - 1 );

	pNoti->m_llExp			= stResult.m_llExp;
	// Which slot is POINT was settled by a frame, not by the print labels: with
	// the money in +0x88 the shop header showed it as NX Prepaid 5,000 and left
	// POINT at 0 (run 53137107545). So the money the database holds goes to
	// +0x80, which is the POINT the shop prices are drawn in.
	pNoti->m_llMoney		= stResult.m_llMoney;
	pNoti->m_llCash			= 0;

	pNoti->m_nKill			= stResult.m_nKill;
	pNoti->m_nDeath			= stResult.m_nDeath;
	pNoti->m_nHeadKill		= stResult.m_nHeadKill;
	pNoti->m_nHeadDead		= stResult.m_nHeadDead;
	pNoti->m_nWin			= stResult.m_nWin;
	pNoti->m_nLose			= stResult.m_nLose;
	pNoti->m_nDraw			= stResult.m_nDraw;
	pNoti->m_nMaxKill		= stResult.m_nMaxKill;
	pNoti->m_nMaxHeadKill	= stResult.m_nMaxHeadKill;
	pNoti->m_nRank			= stResult.m_nRank;

	pNoti->m_byAge			= static_cast< unsigned char >( i_pMemento->GetAge() );
	pNoti->m_bRealName		= static_cast< unsigned char >( i_pMemento->IsRealName() ? 1 : 0 );

	// The client reads the server name from +0xfc and the ID from the buffer
	// after m_byServerLen, so the name goes in both places.
	strncpy( pNoti->m_strServer, ISERVER()->GetName().GetCSTR(), sizeof( pNoti->m_strServer ) - 1 );
	pNoti->Set( ISERVER()->GetName().GetCSTR(), i_pMemento->GetConnectID());

	STRING strLog;
	strLog.Printf( "Dev\t%s\t%s\tU(%d)\t%s\r\n",
					::Dispatcher::ITIME()->GetTime().GetCSTR(),
					"Nick",
					i_pMemento->GetPlayer()->GetIndex(),
					i_pMemento->GetStock().GetNick() );
	::Dispatcher::ICONSOLE()->Write( strLog );

	// What this packet actually carries for the exp bar. The client computes
	// the bar itself from the grade byte and the 64-bit exp, so these two
	// numbers are the whole of its input: printing them next to the GM_RESULT
	// row says whether a bar at 0.0% is our value or the client's table.
	STRING strMp;
	strMp.Printf( "Dev\t%s\tMyProperty\tU(%d)\tgrade=%d exp=%lld money=%lld\r\n",
					::Dispatcher::ITIME()->GetTime().GetCSTR(),
					i_pMemento->GetPlayer()->GetIndex(),
					static_cast< int >( pNoti->m_byGrade ),
					static_cast< long long >( pNoti->m_llExp ),
					static_cast< long long >( pNoti->m_llMoney ) );
	::Dispatcher::ICONSOLE()->Write( strMp );

	ICASTER()->Cast( i_pMemento->GetPlayer(), pNoti );
}

inline void
Logined::castRank( Memento * i_pMemento )
{
	typedef					::Packet::Login::SN_Ranking
							SN_RANKING;

	CSTRING * pRank			= ISERVER()->GetRank()->GetRank();
	if( pRank == NULL )
	{
		return;
	}

	CSTRING & strRank		= * pRank;

	SN_RANKING * pNoti		= ::Packet::Builder::Build<SN_RANKING>();
	pNoti->SetText( strRank.GetCSTR() );
	
	ICASTER()->Cast( i_pMemento->GetPlayer(), pNoti );
}

} /* Login */
} /* State */				} /* Player */				} /* GameServer */
