#include "StdAfx.h"

#include "./Init.h"
#include "./Logining.h"
#include "./Closing.h"
#include "../../Memento.h"
#include "../../../Query.h"
#include "../../../IServer.h"
#include "../../../IChannel.h"
#include "../../../ICaster.h"
#include "../../../../Share/Packet/Builder.h"
#include "../../../../Share/Packet/Login.h"
#include "../../../../Dispatcher/IQuery.h"
#include "../../../../Dispatcher/IConsole.h"
#include "../../../../Dispatcher/ITime.h"

#include "../../../../NetmarbleLib/CPSSOLib.h"
#include "../StateDebug.h"

namespace GameServer {		namespace Player {			namespace State {
namespace Login {

Init::Init()
{
	this->install();
}

Init::~Init()
{
	this->uninstall();
}

CBOOL
Init::OnPacket( Memento * i_pMemento, PACKET * i_pPacket )
{
	namespace				L = ::Packet::Login;
	typedef					Query::Session
							SESSION;

	switch( i_pPacket->GetCommand() )
	{
	case L::CQ_Login::s_nCode :
		return this->onGamehiLogin( i_pMemento, i_pPacket );
		break;

	case L::CQ_LoginNetmarble::s_nCode :
		return this->onNetmarbleLogin( i_pMemento, i_pPacket );
		break;

	case L::CQ_PreAuthRequest::s_nCode :
		return this->onPreAuthRequest( i_pMemento, i_pPacket );
		break;

	case L::s_nPreAuthProofCode :
		return this->onPreAuthProof( i_pMemento, i_pPacket );
		break;

	default:
		i_pMemento->SetState( CLOSING() );
		return FALSE;
	}

	return TRUE;
}

void
Init::OnClose( Memento * i_pMemento )
{
//	DEBUG_BREAK;
}

void
Init::OnResponse( Memento * i_pMemento, IQUERY * i_pQuery )
{
	typedef					Query::Session
							SESSION;
	typedef					::Packet::Login::CQ_Login
							CQ_LOGIN;

	// The only query a connection asks for while it is in this state is the
	// ticket. Anything else here is a bug, not a login.
	if( i_pQuery->GetCode() != SESSION::E_CODE::REQ_TICKET )
	{
		// Same class as Ready::OnResponse: an answer for a query this state never
		// asked is a race the protocol allows, not a programmer's mistake. Log it
		// and keep the server up.
		LogLateQuery( "Init", i_pQuery );
		return;
	}

	INT nRtn				= -1;
	STRING strUserNo;

	try
	{
		nRtn				= IQUERY::IRESPONSER()->ReadInt( i_pQuery, STRING( "@o_rtn" ) );
		strUserNo			= IQUERY::IRESPONSER()->ReadString( i_pQuery, STRING( "@o_user_no" ) );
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

		nRtn				= -1;
	}
	catch( ... )
	{
		nRtn				= -1;
	}

	if( i_pQuery->GetResult() == IQUERY::E_RESULT::FAIL )
	{
		nRtn				= -1;
	}

	STRING strLog;
	if( nRtn != 0 || strUserNo.GetCSTR()[ 0 ] == '\0' )
	{
		// No ticket for this address inside the window, a ticket that was
		// already used, or a store that did not answer: all three are the same
		// answer to the player. The log keeps the difference, because a -2 on a
		// quiet server is somebody replaying a ticket.
		strLog.Printf( "Dev\tPreAuth 113 refused: no launch ticket for %s within %d seconds (rtn %d)\r\n",
					   i_pMemento->GetIP().GetCSTR(), (int)s_nTicketWindowSeconds, (int)nRtn );
		::Dispatcher::ICONSOLE()->Output( strLog );

		this->refuseLogin( i_pMemento, "Sign in again from the launcher." );
		return;
	}

	strLog.Printf( "Dev\tPreAuth 113 accepted: launch ticket consumed for %s, user_no %s\r\n",
				   i_pMemento->GetIP().GetCSTR(), strUserNo.GetCSTR() );
	::Dispatcher::ICONSOLE()->Output( strLog );

	// Hand the existing 100 path the packet it would have received, built from
	// the ticket's account. Nothing below this line changes: the database login,
	// 101 with result 0 and the index, the nick, the channel list.
	char					aBuffer[ sizeof( CQ_LOGIN ) ];
	::ZeroMemory( aBuffer, sizeof( aBuffer ) );

	CQ_LOGIN * pLogin		= reinterpret_cast< CQ_LOGIN * >( aBuffer );
	pLogin->Set( i_pMemento->GetIP().GetCSTR(), strUserNo.GetCSTR(), "" );
	// Set() fills the body and the length but not the command, and onGamehiLogin
	// asserts on it; a zeroed buffer would trip that assert in a Debug build.
	pLogin->SetCommand( CQ_LOGIN::s_nCode );

	this->onGamehiLogin( i_pMemento, reinterpret_cast< PACKET * >( pLogin ) );
}

inline void
Init::onDevLogin( Memento * i_pMemento, PACKET * i_pPacket )
{
#ifndef _DEVDEBUG
	DEBUG_BREAK;
#endif

	typedef					::Packet::Login::CQ_Login
							CQ_LOGIN;
	typedef					Query::Session
							SESSION;
	typedef					::LogicObject::Player::Type
							TYPE;

	INT nCodeH				= 5052;
	INT nCodeL				= 5000001;

	INT nAdd				= ( i_pMemento->GetPlayer()->GetIndex() % 30 ) + 1;

	nCodeL					+= nAdd;

	String<TYPE::s_nUserNo> strCode;
	strCode.Printf( "0%d%d", nCodeH, nCodeL );

	CQ_LOGIN * pReq		= static_cast<CQ_LOGIN *>( i_pPacket );

	i_pMemento->SetUserNo( strCode );
	i_pMemento->SetClientIP( Memento::IPADDR( pReq->GetIP() ) );
	//if( ( i_pMemento->GetIP() == i_pMemento->GetClientIP() ) == FALSE )
	//{
	//	i_pMemento->DisableSuperPeer();
	//}

	INT nResult = -99;
	
	//STRING strLog;
	//strLog.Printf( "[DB_REQ][%s] %d %s\r\n", ::Dispatcher::ITIME()->GetTime().GetCSTR(), SESSION::E_CODE::REQ_LOGIN, i_pMemento->GetUserNo().GetCSTR() );
	//::Dispatcher::ICONSOLE()->Write( strLog );

	try
	{
		IQUERY * pQuery			= IQUERY::IFACTORY()->Create( SESSION::E_CODE::REQ_LOGIN );

		pQuery->GetLog().Printf( "%s\r\n", i_pMemento->GetUserNo().GetCSTR() );

		IQUERY::IBUILDER()->Build( pQuery, STRING( "SP_GS_MB_LOGIN" ) );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@i_user_no" ), STRING( i_pMemento->GetUserNo().GetCSTR() ), TRUE, 12 );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@i_login_flag" ), 1, TRUE );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@i_ipt_ip_addr" ), STRING( i_pMemento->GetIP().GetCSTR() ), TRUE, 15 );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@i_ServerID" ), ISERVER()->GetID(), TRUE, 4 );
		IQUERY::IBUILDER()->BuildLowStr( pQuery, STRING( "@i_comm" ), String<601>( pReq->GetMemo() ).GetCSTR(), TRUE, 600 );
		
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_user_nick" ), STRING( "" ), FALSE, 40 );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_a_model_id" ), nResult, FALSE );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_a_headskin_id" ), nResult, FALSE );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_a_bodyskin_id" ), nResult, FALSE );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_b_model_id" ), nResult, FALSE );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_b_headskin_id" ), nResult, FALSE );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_b_bodyskin_id" ), nResult, FALSE );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_conn_no" ), STRING( "" ), FALSE, 16 );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_sp_rtn" ), nResult, FALSE );

		IQUERY::IREQUESTER()->Regist( pQuery, i_pMemento->GetPlayer() );
	}
	catch(_com_error &e)
	{
		::_bstr_t clsSource( e.Source() );
		::_bstr_t clsDetail( e.Description() );

		STRING strSource;
		STRING strDetail;
		strSource.Printf( "Dev\t[REQ_ERR] Source: %s\r\n", static_cast<CHAR *>( clsSource ) );
		strDetail.Printf( "Dev\t[REQ_ERR] Detail: %s\r\n", static_cast<CHAR *>( clsDetail ) );

		::Dispatcher::ICONSOLE()->Write( strSource );
		::Dispatcher::ICONSOLE()->Write( strDetail );

		IPlayer::ISESSION()->Close( i_pMemento->GetPlayer() );
	}
	catch( ... )
	{
		IPlayer::ISESSION()->Close( i_pMemento->GetPlayer() );
	}
	
	i_pMemento->SetAge( 20 );
	i_pMemento->SetRealName( TRUE );

	i_pMemento->SetState( LOGINING() );

	return;

}

inline CBOOL
Init::onGamehiLogin( Memento * i_pMemento, PACKET * i_pPacket )
{
	if( ISERVER()->CanLoginGamehi() == FALSE )
	{
		i_pMemento->SetState( CLOSING() );
		return FALSE;
	}

#ifdef _DEVDEBUG
	this->onDevLogin( i_pMemento, i_pPacket );
	return TRUE;
#endif

	typedef					::Packet::Login::CQ_Login
							CQ_LOGIN;
	typedef					Query::Session
							SESSION;

	Assert( i_pPacket->GetCommand() == CQ_LOGIN::s_nCode );

	CQ_LOGIN * pReq		= static_cast<CQ_LOGIN *>( i_pPacket );

	i_pMemento->SetUserNo( pReq->GetUserNo() );
	i_pMemento->SetClientIP( Memento::IPADDR( pReq->GetIP() ) );

	INT nResult = -99;
	
	//STRING strLog;
	//strLog.Printf( "[DB_REQ][%s] %d %s\r\n", ::Dispatcher::ITIME()->GetTime().GetCSTR(), SESSION::E_CODE::REQ_LOGIN, i_pMemento->GetUserNo().GetCSTR() );
	//::Dispatcher::ICONSOLE()->Write( strLog );

	try
	{
		IQUERY * pQuery			= IQUERY::IFACTORY()->Create( SESSION::E_CODE::REQ_LOGIN );

		pQuery->GetLog().Printf( "%s\r\n", i_pMemento->GetUserNo().GetCSTR() );

		IQUERY::IBUILDER()->Build( pQuery, STRING( "SP_GS_MB_LOGIN" ) );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@i_user_no" ), STRING( i_pMemento->GetUserNo().GetCSTR() ), TRUE, 12 );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@i_login_flag" ), 1, TRUE );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@i_ipt_ip_addr" ), STRING( i_pMemento->GetIP().GetCSTR() ), TRUE, 15 );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@i_ServerID" ), ISERVER()->GetID(), TRUE, 4 );
		IQUERY::IBUILDER()->BuildLowStr( pQuery, STRING( "@i_comm" ), String<601>( pReq->GetMemo() ).GetCSTR(), TRUE, 600 );
		
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_user_nick" ), STRING( "" ), FALSE, 40 );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_a_model_id" ), nResult, FALSE );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_a_headskin_id" ), nResult, FALSE );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_a_bodyskin_id" ), nResult, FALSE );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_b_model_id" ), nResult, FALSE );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_b_headskin_id" ), nResult, FALSE );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_b_bodyskin_id" ), nResult, FALSE );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_conn_no" ), STRING( "" ), FALSE, 16 );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_sp_rtn" ), nResult, FALSE );

		IQUERY::IREQUESTER()->Regist( pQuery, i_pMemento->GetPlayer() );
	}
	catch(_com_error &e)
	{
		::_bstr_t clsSource( e.Source() );
		::_bstr_t clsDetail( e.Description() );

		STRING strSource;
		STRING strDetail;
		strSource.Printf( "Dev\t[REQ_ERR] Source: %s\r\n", static_cast<CHAR *>( clsSource ) );
		strDetail.Printf( "Dev\t[REQ_ERR] Detail: %s\r\n", static_cast<CHAR *>( clsDetail ) );

		::Dispatcher::ICONSOLE()->Write( strSource );
		::Dispatcher::ICONSOLE()->Write( strDetail );

		IPlayer::ISESSION()->Close( i_pMemento->GetPlayer() );
	}
	catch( ... )
	{
		IPlayer::ISESSION()->Close( i_pMemento->GetPlayer() );
	}

	i_pMemento->SetAge( 20 );
	i_pMemento->SetRealName( TRUE );
	
	i_pMemento->SetState( LOGINING() );

	return TRUE;
}

inline CBOOL
Init::onNetmarbleLogin( Memento * i_pMemento, PACKET * i_pPacket )
{
	if( ISERVER()->CanLoginNetmarble() == FALSE )
	{
		i_pMemento->SetState( CLOSING() );
		return FALSE;
	}

	namespace				L = ::Packet::Login;
	typedef					Query::Session
							SESSION;

	Assert( i_pPacket->GetCommand() == L::CQ_LoginNetmarble::s_nCode );

	L::CQ_LoginNetmarble *
	pReq					= static_cast<L::CQ_LoginNetmarble *>( i_pPacket );

	CHAR strVal[1024] = {0,};

	//if( IsCPTimeOut( pReq->GetCpCookie() ) == TRUE )
	//{
	//	L::SA_Login * pRep	= ::Packet::Builder::Build<L::SA_Login>();
	//	pRep->m_byResult	= static_cast<SHORT>( L::SA_Login::E_RESULT::FAIL_NETMARBLE_TIMEOUT );
	//	ICASTER()->Cast( i_pMemento->GetPlayer(), pRep );
	//	i_pMemento->SetState( CLOSING() );
	//	return FALSE;
	//}

	if( ::GetCPCookieValue( pReq->GetCpCookie(), "UserID", strVal ) == FALSE )
	{
		L::SA_Login * pRep	= ::Packet::Builder::Build<L::SA_Login>();
		pRep->m_byResult	= static_cast<SHORT>( L::SA_Login::E_RESULT::FAIL_NETMARBLE_DEC );
		ICASTER()->Cast( i_pMemento->GetPlayer(), pRep );
		i_pMemento->SetState( CLOSING() );
		return TRUE;
	}
	STRING strID( strVal );
	if( ::GetCPCookieValue( pReq->GetCpCookie(), "Name", strVal ) == FALSE )
	{
		L::SA_Login * pRep	= ::Packet::Builder::Build<L::SA_Login>();
		pRep->m_byResult	= static_cast<SHORT>( L::SA_Login::E_RESULT::FAIL_NETMARBLE_DEC );
		ICASTER()->Cast( i_pMemento->GetPlayer(), pRep );
		i_pMemento->SetState( CLOSING() );
		return TRUE;
	}
	STRING strName( strVal );
	if( ::GetCPCookieValue( pReq->GetCpCookie(), "Sex", strVal ) == FALSE )
	{
		L::SA_Login * pRep	= ::Packet::Builder::Build<L::SA_Login>();
		pRep->m_byResult	= static_cast<SHORT>( L::SA_Login::E_RESULT::FAIL_NETMARBLE_DEC );
		ICASTER()->Cast( i_pMemento->GetPlayer(), pRep );
		i_pMemento->SetState( CLOSING() );
		return TRUE;
	}
	CINT nSex				= ::atoi( strVal );
	if( ::GetCPCookieValue( pReq->GetCpCookie(), "UniID", strVal ) == FALSE )
	{
		L::SA_Login * pRep	= ::Packet::Builder::Build<L::SA_Login>();
		pRep->m_byResult	= static_cast<SHORT>( L::SA_Login::E_RESULT::FAIL_NETMARBLE_DEC );
		ICASTER()->Cast( i_pMemento->GetPlayer(), pRep );
		i_pMemento->SetState( CLOSING() );
		return TRUE;
	}
	i_pMemento->SetUserNo( strVal );
	if( ::GetCPCookieValue( pReq->GetCpCookie(), "Age", strVal ) == FALSE )
	{
		L::SA_Login * pRep	= ::Packet::Builder::Build<L::SA_Login>();
		pRep->m_byResult	= static_cast<SHORT>( L::SA_Login::E_RESULT::FAIL_NETMARBLE_DEC );
		ICASTER()->Cast( i_pMemento->GetPlayer(), pRep );
		i_pMemento->SetState( CLOSING() );
		return TRUE;
	}
	i_pMemento->SetAge( ::atoi( strVal ) );
	if( ::GetCPCookieValue( pReq->GetCpCookie(), "Certificate", strVal ) == FALSE )
	{
		L::SA_Login * pRep	= ::Packet::Builder::Build<L::SA_Login>();
		pRep->m_byResult	= static_cast<SHORT>( L::SA_Login::E_RESULT::FAIL_NETMARBLE_DEC );
		ICASTER()->Cast( i_pMemento->GetPlayer(), pRep );
		i_pMemento->SetState( CLOSING() );
		return TRUE;
	}
	i_pMemento->SetRealName( ::atoi( strVal ) );

	i_pMemento->SetClientIP( Memento::IPADDR( pReq->GetIP() ) );

	INT nResult = -99;
	
	try
	{
		IQUERY * pQuery			= IQUERY::IFACTORY()->Create( SESSION::E_CODE::REQ_LOGIN_NETMARBLE );

		pQuery->GetLog().Printf( "%s\r\n", i_pMemento->GetUserNo().GetCSTR() );

		IQUERY::IBUILDER()->Build( pQuery, STRING( "SP_GS_MB_LOGIN_NETMARBLE" ) );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@i_user_id" ), strID, TRUE, 40 );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@i_user_no" ), STRING( i_pMemento->GetUserNo().GetCSTR() ), TRUE, 12 );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@i_user_age" ), i_pMemento->GetAge(), TRUE );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@i_user_name" ), strName, TRUE, 20 );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@i_user_sex" ), nSex, TRUE );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@i_login_flag" ), 1, TRUE );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@i_ipt_ip_addr" ), STRING( i_pMemento->GetIP().GetCSTR() ), TRUE, 15 );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@i_ServerID" ), ISERVER()->GetID(), TRUE, 4 );
		IQUERY::IBUILDER()->BuildLowStr( pQuery, STRING( "@i_comm" ), String<601>( pReq->GetMemo() ).GetCSTR(), TRUE, 600 );
		
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_user_nick" ), STRING( "" ), FALSE, 40 );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_a_model_id" ), nResult, FALSE );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_a_headskin_id" ), nResult, FALSE );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_a_bodyskin_id" ), nResult, FALSE );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_b_model_id" ), nResult, FALSE );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_b_headskin_id" ), nResult, FALSE );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_b_bodyskin_id" ), nResult, FALSE );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_conn_no" ), STRING( "" ), FALSE, 16 );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_sp_rtn" ), nResult, FALSE );

		IQUERY::IREQUESTER()->Regist( pQuery, i_pMemento->GetPlayer() );
	}
	catch(_com_error &e)
	{
		::_bstr_t clsSource( e.Source() );
		::_bstr_t clsDetail( e.Description() );

		STRING strSource;
		STRING strDetail;
		strSource.Printf( "Dev\t[REQ_ERR] Source: %s\r\n", static_cast<CHAR *>( clsSource ) );
		strDetail.Printf( "Dev\t[REQ_ERR] Detail: %s\r\n", static_cast<CHAR *>( clsDetail ) );

		::Dispatcher::ICONSOLE()->Write( strSource );
		::Dispatcher::ICONSOLE()->Write( strDetail );

		IPlayer::ISESSION()->Close( i_pMemento->GetPlayer() );
	}
	catch( ... )
	{
		IPlayer::ISESSION()->Close( i_pMemento->GetPlayer() );
	}
	
	i_pMemento->SetState( LOGINING() );

	return TRUE;
}

// ---------------------------------------------------------------------------
//  The revo client's handshake.
//
//  111 -> 112 with a 32-byte nonce, and the connection stays open. The nonce is
//  not kept: the client echoes it inside the 113 ciphertext, and since 113 is
//  never decrypted there is nothing to compare it against.
//
//  113 -> the normal login, but only when this connection has a launch ticket.
//
//  Where the identity comes from
//  -----------------------------
//  The client's 113 is 384 bytes of RSA-3072-OAEP ciphertext to a public key
//  whose private half is not in the distribution (docs/02, section 1.2), so the
//  account inside it cannot be read, and it is never guessed at. The account is
//  the one the site minted a ticket for: the login service (server/login) runs
//  SA_IssueLaunchTicket after the password check and records the address the
//  player signed in from, and this server consumes that ticket, once, for the
//  address it sees on the socket. The stored procedure decides - one UPDATE -
//  so two connections cannot both take the same ticket.
//
//  Nothing here reads Config.ini. PreAuthUserNo was the test shortcut that made
//  every client log in as one account; it is gone, and a Config.ini that still
//  carries it gets a line in the log saying it is ignored.
// ---------------------------------------------------------------------------
CBOOL
Init::onPreAuthRequest( Memento * i_pMemento, PACKET * i_pPacket )
{
	typedef					::Packet::Login::SN_PreAuthNonce
							SN_NONCE;

	// PreAuthUserNo decided who logged in until now. Identity is the launch
	// ticket, so the key is not read anywhere any more. Say so when an operator
	// still has it: a stale Config.ini must not look like it is still choosing.
	STRING strLegacy		= ::Dispatcher::ICONSOLE()->Read( STRING( "PreAuthUserNo" ) );
	if( strLegacy.GetCSTR()[ 0 ] != '\0' )
	{
		STRING strWarn;
		strWarn.Printf( "Dev\tConfig.ini still sets PreAuthUserNo = %s; it is ignored. The account comes from the launch ticket.\r\n",
						strLegacy.GetCSTR() );
		::Dispatcher::ICONSOLE()->Output( strWarn );
	}

	unsigned char			byNonce[ 32 ];
	for( int i = 0; i < (int)sizeof( byNonce ); i++ )
	{
		byNonce[ i ]		= (unsigned char)( ::rand() & 0xff );
	}

	SN_NONCE * pAck			= ::Packet::Builder::Build<SN_NONCE>();
	::memcpy( pAck->m_byNonce, byNonce, sizeof( byNonce ) );

	// Output, not Write: Write never reaches dbg.txt, and this line has to be
	// in the log so a crash in the send below names itself instead of being
	// inferred from the exit code.
	STRING strBefore;
	strBefore.Printf( "Dev\tPreAuth 111 received, sending 112 (length %d, command %d)\r\n",
					  (int)pAck->GetLength(), (int)pAck->GetCommand() );
	::Dispatcher::ICONSOLE()->Output( strBefore );

	ICASTER()->Cast( i_pMemento->GetPlayer(), pAck );

	STRING strAfter;
	strAfter.Printf( "Dev\tPreAuth 112 sent\r\n" );
	::Dispatcher::ICONSOLE()->Output( strAfter );

	return TRUE;
}

CBOOL
Init::onPreAuthProof( Memento * i_pMemento, PACKET * i_pPacket )
{
	typedef					Query::Session
							SESSION;

	INT nRtn				= -1;
	STRING strIp( i_pMemento->GetIP().GetCSTR() );

	// The address is the one this server sees on the socket, never one the
	// client claims: Memento::Capture took it from the peer when the connection
	// was accepted, and nothing the client sends can change it.
	try
	{
		IQUERY * pQuery		= IQUERY::IFACTORY()->Create( SESSION::E_CODE::REQ_TICKET );

		pQuery->GetLog().Printf( "%s\r\n", strIp.GetCSTR() );

		IQUERY::IBUILDER()->Build( pQuery, STRING( "SA_ConsumeLaunchTicketByIp" ) );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@i_ip" ), strIp, TRUE, 45 );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@i_window_seconds" ), (INT)s_nTicketWindowSeconds, TRUE );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_rtn" ), nRtn, FALSE );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_user_no" ), STRING( "" ), FALSE, 20 );

		IQUERY::IREQUESTER()->Regist( pQuery, i_pMemento->GetPlayer() );
	}
	catch( _com_error & e )
	{
		::_bstr_t clsSource( e.Source() );
		::_bstr_t clsDetail( e.Description() );

		STRING strSource;
		STRING strDetail;
		strSource.Printf( "Dev\t[REQ_ERR] Source: %s\r\n", static_cast<CHAR *>( clsSource ) );
		strDetail.Printf( "Dev\t[REQ_ERR] Detail: %s\r\n", static_cast<CHAR *>( clsDetail ) );

		::Dispatcher::ICONSOLE()->Write( strSource );
		::Dispatcher::ICONSOLE()->Write( strDetail );

		this->refuseLogin( i_pMemento, "The sign-in service is not ready." );
		return FALSE;
	}
	catch( ... )
	{
		this->refuseLogin( i_pMemento, "The sign-in service is not ready." );
		return FALSE;
	}

	// The answer arrives in OnResponse, and the connection stays in this state
	// until it does, so nothing else can be read from it in between.
	return TRUE;
}

void
Init::refuseLogin( Memento * i_pMemento, const char * i_strText )
{
	typedef					::Packet::Login::SN_LoginRefused
							SN_REFUSED;

	// 101 with result 12 is the only refusal the client renders from text we
	// choose (CShell 0x1015f30b): it shows the text and returns to the login
	// screen, which is what a player with no ticket should see.
	SN_REFUSED * pRep		= ::Packet::Builder::Build<SN_REFUSED>();
	pRep->Set( i_strText );

	ICASTER()->Cast( i_pMemento->GetPlayer(), pRep );

	i_pMemento->SetState( CLOSING() );
}

} /* Login */
} /* State */				} /* Player */				} /* GameServer */