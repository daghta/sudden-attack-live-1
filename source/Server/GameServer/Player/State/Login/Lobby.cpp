#include "StdAfx.h"

#include "./Lobby.h"
#include "./Ready.h"
#include "../Buff/BuffRoom.h"
#include "../Fin.h"
#include "../CommonProcess/OnWhisper.h"
#include "../CommonProcess/OnFind.h"
#include "../../../IChannel.h"
#include "../../../IServer.h"
#include "../../../IRoom.h"
#include "../../../ICaster.h"
#include "../../../ILog.h"
#include "../../../Player/IResult.h"

#include "../../../../Dispatcher/ITime.h"
#include "../../../../Dispatcher/IConsole.h"
#include "../../../../Share/Packet/Builder.h"
#include "../../../../Share/Packet/Service/Player.h"
#include "../../../../Share/Packet/Service/Achievement.h"
#include "../../Achievement/Cast.h"
#include "../../Clan/Cast.h"
#include "../../../Query.h"
#include "../../../../Dispatcher/IQuery.h"
#include "../../../../Share/Packet/Service/Room.h"
#include "../../../../Share/Packet/Service/Channel.h"
#include "../../../../Share/Packet/Service/Play.h"
#include "../../../../Share/Packet/Service/Game.h"
#include "../../../../Share/Packet/Service/Clan.h"
#include "../../../../Share/Packet/Service/Item.h"
#include "../../../Clan.h"
#include "../../../IPlayer.h"
#include "../StateDebug.h"
#include "./ShopList.h"

namespace GameServer {		namespace Player {			namespace State {
namespace Login {

Lobby::Lobby()
{
	this->install();
}

Lobby::~Lobby()
{
	this->uninstall();
}

CBOOL
Lobby::OnPacket( Memento * i_pMemento, PACKET * i_pPacket )
{
	namespace				R = ::Packet::Service::Room;
	namespace				C = ::Packet::Service::Channel;
	namespace				P = ::Packet::Service::Player;
	namespace				CL = ::Packet::Service::Clan;
	namespace				I = ::Packet::Service::Item;
	switch( i_pPacket->GetCommand() )
	{
	case C::CN_Away::s_nCode :
		this->onAwayChannel( i_pMemento );
		break;

	case C::CQ_QuickJoin::s_nCode :
		this->onQuickChannel( i_pMemento, i_pPacket );
		break;

	case R::CQ_Join::s_nCode :
		this->onJoinRoom( i_pMemento, i_pPacket );
		break;

	case R::CQ_QuickJoin::s_nCode :
		this->onQuickJoinRoom( i_pMemento, i_pPacket );
		break;

	case R::CQ_Create::s_nCode :
		this->onCreateRoom( i_pMemento, i_pPacket );
		break;

	case P::CQ_Find::s_nCode :
		CommonProcess::OnFind::Execute( i_pMemento, i_pPacket );
		break;

	case R::NN_Chat::s_nCode :
		this->onChat( i_pMemento, i_pPacket );
		break;

	case P::NN_Whisper::s_nCode :
		CommonProcess::OnWhisper::Execute( i_pMemento, i_pPacket );
		break;

	case P::CN_Info::s_nCode :
		this->onInfo( i_pMemento, i_pPacket );
		break;

	// The shop. 700 opens it and 704 closes it; both are also routed from
	// Ready and BuffRoom through OnItemPacket, because the shop button is on
	// more than one screen.
	case I::CN_EnterShop::s_nCode :
		this->onEnterShop( i_pMemento );
		break;

	case I::CN_ExitShop::s_nCode :
		this->onExitShop( i_pMemento, i_pPacket );
		break;

	case I::CQ_Buy::s_nCode :
		this->onBuyItem( i_pMemento, i_pPacket );
		break;

	case ::Packet::Service::Buddy::CQ_Add::s_nCode :
		this->onBuddyAdd( i_pMemento, i_pPacket );
		break;

	case ::Packet::Service::Buddy::CQ_InviteAck::s_nCode :
		this->onBuddyInviteAck( i_pMemento, i_pPacket );
		break;

	case ::Packet::Service::Buddy::CQ_Remove::s_nCode :
		this->onBuddyRemove( i_pMemento, i_pPacket );
		break;

	default :
		// The record screen's requests can arrive here too: see
		// OnAchievementPacket.
		if( this->OnItemPacket( i_pMemento, i_pPacket ) == TRUE )
		{
			return TRUE;
		}

		if( this->OnAchievementPacket( i_pMemento, i_pPacket ) == TRUE )
		{
			return TRUE;
		}

		this->OnClanPacket( i_pMemento, i_pPacket );
		return TRUE;
	}

	return TRUE;
}

void
Lobby::OnClose( Memento * i_pMemento )
{
	IChannel * pChannel		= i_pMemento->GetChannel();
	pChannel->GetLobby()->RemovePlayer( i_pMemento->GetPlayer() );
	i_pMemento->SetRoom( NULL );
	i_pMemento->SetChannel( NULL );

	i_pMemento->GetPlayer()->LogoutProcess();
	i_pMemento->SetState( FIN() );
}

void
Lobby::OnResponse( Memento * i_pMemento, IQUERY * i_pQuery )
{
	LogQueryInWrongState( "Lobby" );
}

inline void
Lobby::onAwayChannel( Memento * i_pMemento )
{
	namespace				C = ::Packet::Service::Channel;

	IChannel * pChannel		= i_pMemento->GetChannel();
	pChannel->GetLobby()->RemovePlayer( i_pMemento->GetPlayer() );
	i_pMemento->SetRoom( NULL );
	i_pMemento->SetChannel( NULL );
	i_pMemento->SetState( READY() );

	C::SN_Info * pInfo		= ::Packet::Builder::Build<C::SN_Info>();
	pInfo->m_byChannelCount	= ISERVER()->GetChannelCount();
	ICASTER()->Cast( i_pMemento->GetPlayer(), pInfo );

	pChannel				= ISERVER()->GetFirstChannel();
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

void
Lobby::TestCreateRoom( Memento * i_pMemento )
{
	namespace				R = ::Packet::Service::Room;
	typedef					::LogicObject::Room::Option
							OPTION;

	R::CQ_Create * pReq		= ::Packet::Builder::Build<R::CQ_Create>();

	const char * pstrName	= "Test Room";
	int i = 0;
	for( ; i < (int)sizeof( pReq->m_strName ) - 1 && pstrName[ i ] != '\0'; i++ )
	{
		pReq->m_strName[ i ]= pstrName[ i ];
	}
	pReq->m_strName[ i ]	= '\0';
	pReq->m_strPass[ 0 ]	= '\0';

	pReq->m_stOption.SetMode( OPTION::E_MODE::RESPAWN );
	pReq->m_stOption.SetTeamMax( OPTION::E_TEAMMAX::VS1_1 );
	pReq->m_stOption.SetMapIndex( 0 );
	pReq->m_stOption.SetRoundLimit( 1 );

	this->onCreateRoom( i_pMemento, pReq );
}

void
Lobby::TestStartMatch( Memento * i_pMemento )
{
	namespace				P = ::Packet::Service::Play;

	// 408 only, and the 2009 client is why. 408 is SN_Host, which the client
	// handles in CNetwork::SC_StartHost (clientshellshared/Network.cpp:2101) by
	// calling g_pScreenRoom->StartHost(): the host starts a local server and
	// plays on it. 301 is SN_Play, handled by SC_StartGame (Network.cpp:2130)
	// with StartGameAsClient(ip, port, spectator): a joiner connecting to that
	// host. A one-player room has no joiner, so the player gets the host
	// mandate and nothing else.
	//
	// The port in 408 is a hint. The 2009 host reports the port it actually
	// took in 409 (CS_StartHostReply, Network.cpp:757-766, m_nPort =
	// g_pLTClient->GetHostPort()), and that is the port the server must use in
	// the 301 it sends to everyone else. So this fills the field with a free
	// port next to the server and lets 409 settle the real one.
	INT nPort				= 0;
	try
	{
		nPort				= atoi( ::Dispatcher::ICONSOLE()->Read( STRING( "MatchPort" ) ).GetCSTR() );
		if( nPort <= 0 )
		{
			nPort			= atoi( ::Dispatcher::ICONSOLE()->Read( STRING( "Port" ) ).GetCSTR() ) + 1;
		}
	}
	catch( ... )
	{
		nPort				= 0;
	}
	if( nPort <= 0 )
	{
		nPort				= 12001;
	}

	P::SN_Host * pHost		= ::Packet::Builder::Build<P::SN_Host>();
	pHost->m_nPort			= static_cast<CWORD>( nPort );
	pHost->SetIP( i_pMemento->GetClientIP().GetCSTR() );
	ICASTER()->Cast( i_pMemento->GetPlayer(), pHost );
}

inline void
Lobby::onJoinRoom( Memento * i_pMemento, PACKET * i_pPacket )
{
	namespace				R = ::Packet::Service::Room;
	namespace				P = ::Packet::Service::Player;
	R::CQ_Join * pReq		= static_cast<R::CQ_Join *>( i_pPacket );
	R::SA_Join * pAck		= ::Packet::Builder::Build<R::SA_Join>();

	IRoom * pRoom			= i_pMemento->GetChannel()->Search( pReq->m_nRoomIndex );

	if( pRoom == NULL )
	{
		pAck->m_byResult	= R::SA_Join::E_RESULT::NOT_EXIST;
		pAck->m_nRoomIndex	= pReq->m_nRoomIndex;
		ICASTER()->Cast( i_pMemento->GetPlayer(), pAck );
		return;
	}

	switch( pRoom->IsJoinable( pReq->m_strPass ) )
	{
	case IRoom::E_JOIN::SUCCESS :
		break;

	case IRoom::E_JOIN::FULL :
		pAck->m_byResult	= R::SA_Join::E_RESULT::FULL;
		pAck->m_nRoomIndex	= pReq->m_nRoomIndex;
		ICASTER()->Cast( i_pMemento->GetPlayer(), pAck );
		return;

	case IRoom::E_JOIN::WRONG_PASS :
		pAck->m_byResult	= R::SA_Join::E_RESULT::WRONG_PASS;
		pAck->m_nRoomIndex	= pReq->m_nRoomIndex;
		ICASTER()->Cast( i_pMemento->GetPlayer(), pAck );
		return;

	case IRoom::E_JOIN::PLAYING :
		pAck->m_byResult	= R::SA_Join::E_RESULT::PLAYING;
		pAck->m_nRoomIndex	= pReq->m_nRoomIndex;
		ICASTER()->Cast( i_pMemento->GetPlayer(), pAck );
		return;

	default :
		DEBUG_BREAK;
		break;
	}

	i_pMemento->SetTeam( this->choiceTeam( pRoom ) );

	pAck->m_byResult		= R::SA_Join::E_RESULT::SUCCESS;
	pAck->m_nRoomIndex		= pRoom->GetIndex();
	pAck->m_byPlayerCount	= pRoom->GetPlayerCount();
	pAck->m_byTeam			= i_pMemento->GetTeam();
	pAck->m_stOption		= pRoom->GetOption();
	ICASTER()->Cast( i_pMemento->GetPlayer(), pAck );

	i_pMemento->SetReady( FALSE );
	pRoom->AddPlayer( i_pMemento->GetPlayer() );	
	pRoom->GetChannel()->GetLobby()->RemovePlayer( i_pMemento->GetPlayer() );
	i_pMemento->SetRoom( pRoom );

	i_pMemento->SetState( Buff::BUFFROOM() );
}

inline void
Lobby::onQuickJoinRoom( Memento * i_pMemento, PACKET * i_pPacket )
{
	namespace				R = ::Packet::Service::Room;
	namespace				P = ::Packet::Service::Player;
	R::CQ_QuickJoin * pReq	= static_cast<R::CQ_QuickJoin *>( i_pPacket );
	R::SA_QuickJoin * pAck	= ::Packet::Builder::Build<R::SA_QuickJoin>();

	IRoom * pRoom			= this->findFreeRoom( i_pMemento );

	if( pRoom == NULL )
	{
		pAck->m_byResult	= R::SA_QuickJoin::E_RESULT::FULL;
		ICASTER()->Cast( i_pMemento->GetPlayer(), pAck );
		return;
	}

	i_pMemento->SetTeam( this->choiceTeam( pRoom ) );

	pAck->m_byResult		= R::SA_QuickJoin::E_RESULT::SUCCESS;
	pAck->m_nRoomIndex		= pRoom->GetIndex();
	pAck->m_byPlayerCount	= pRoom->GetPlayerCount();
	pAck->m_byTeam			= i_pMemento->GetTeam();
	pAck->m_stOption		= pRoom->GetOption();
	ICASTER()->Cast( i_pMemento->GetPlayer(), pAck );

	i_pMemento->SetReady( FALSE );
	pRoom->AddPlayer( i_pMemento->GetPlayer() );	
	pRoom->GetChannel()->GetLobby()->RemovePlayer( i_pMemento->GetPlayer() );
	i_pMemento->SetRoom( pRoom );

	i_pMemento->SetState( Buff::BUFFROOM() );
}

inline void
Lobby::onCreateRoom( Memento * i_pMemento, PACKET * i_pPacket )
{
	namespace				R = ::Packet::Service::Room;
	namespace				P = ::Packet::Service::Player;
	R::CQ_Create * pReq		= static_cast<R::CQ_Create *>( i_pPacket );

	typedef					::LogicObject::Room::Option::E_MODE
							E_MODE;

	// The mode byte is passed through, not policed. The 2009 server accepted only
	// RESPAWN (3) and BOMB (5) and answered SA_Create FAIL to everything else,
	// which refuses every one of the client's other modes before a room exists.
	// What the room then does with a mode the rest of the server does not
	// implement is not made to look implemented here: the option is stored and
	// relayed exactly as sent, and the places that do switch on the mode say so
	// when they meet one they do not know (BuffRoom.cpp:300, OnReady.cpp:130).
	STRING strMode;
	strMode.Printf( "Room\t%s\tCreate\tname '%s'\tmode %u\tmap %u\tteamMax %u\r\n",
					::Dispatcher::ITIME()->GetTime().GetCSTR(),
					pReq->m_strName,
					static_cast<unsigned int>( pReq->m_stOption.GetMode() ),
					static_cast<unsigned int>( pReq->m_stOption.GetMapIndex() ),
					static_cast<unsigned int>( pReq->m_stOption.GetTeamMax() ) );
	::Dispatcher::ICONSOLE()->Write( strMode );

	i_pMemento->GetChannel()->GetLobby()->RemovePlayer( i_pMemento->GetPlayer() );

	IRoom * pRoom			= IRoom::IFACTORY()->Create( i_pMemento->GetChannel(), i_pMemento->GetPlayer(), pReq->m_strName, pReq->m_strPass, pReq->m_stOption );
	if( pRoom == NULL )
	{
		R::SA_Create * pAck	= ::Packet::Builder::Build<R::SA_Create>();
		pAck->m_byResult	= R::SA_Create::E_RESULT::FAIL;
		ICASTER()->Cast( i_pMemento->GetPlayer(), pAck );
		return;
	}
	i_pMemento->SetRoom( pRoom );

	i_pMemento->GetChannel()->AddRoom( pRoom );

//	i_pMemento->SetTeam( this->choiceTeam( pRoom ) );
	i_pMemento->SetTeam( IPlayer::E_TEAM::RED );
	i_pMemento->SetReady( FALSE );

	R::SA_Create * pAck		= ::Packet::Builder::Build<R::SA_Create>();
	pAck->m_byResult		= R::SA_Create::E_RESULT::SUCCESS;
	pAck->m_nIndex			= pRoom->GetIndex();
	pAck->m_byTeam			= i_pMemento->GetTeam();
	ICASTER()->Cast( i_pMemento->GetPlayer(), pAck );

	i_pMemento->SetState( Buff::BUFFROOM() );
}

inline Lobby::E_TEAM::ENUM
Lobby::choiceTeam( IRoom * i_pRoom )
{
	INT nRed				= 0;
	INT nBlue				= 0;
	IPlayer * pPlayer		= i_pRoom->GetFirstPlayer();
	while( pPlayer != NULL )
	{
		if( pPlayer->GetMemento()->GetTeam() == E_TEAM::RED )
		{
			nRed ++;
		}
		else
		{
			nBlue ++;
		}
		pPlayer				= i_pRoom->GetNextPlayer();
	}
	if( nRed <= nBlue )
	{
		return E_TEAM::RED;
	}
	else
	{
		return E_TEAM::BLUE;
	}
}

inline IRoom *
Lobby::findFreeRoom( Memento * i_pMemento )
{
	IChannel * pChannel		= i_pMemento->GetChannel();
	IRoom * pRoom			= pChannel->GetFirstRoom();
	while( pRoom != NULL )
	{
		if( pRoom->GetOption().CanRunnableInBattle() == FALSE )
		{
			pRoom			= pChannel->GetNextRoom();
			continue;
		}
		if( pRoom->IsJoinable( IRoom::CPASS( "" ) ) == IRoom::E_JOIN::SUCCESS )
		{
			return pRoom;
		}

		pRoom				= pChannel->GetNextRoom();
	}

	pRoom			= pChannel->GetFirstRoom();
	while( pRoom != NULL )
	{
		if( pRoom->IsJoinable( IRoom::CPASS( "" ) ) == IRoom::E_JOIN::SUCCESS )
		{
			return pRoom;
		}

		pRoom				= pChannel->GetNextRoom();
	}
	return NULL;
}

inline void
Lobby::onChat( Memento * i_pMemento, PACKET * i_pPacket )
{
	typedef					::Packet::Service::Room::NN_Chat
							NN_CHAT;
	NN_CHAT * pRelay		= static_cast<NN_CHAT *>( i_pPacket );

	ICASTER()->Cast( i_pMemento->GetRoom(), i_pMemento->GetPlayer(), pRelay );

	STRING					strLog;
	strLog.Printf( "%s\tLOBBY CHAT\t%s\t%s\r\n",
							::Dispatcher::ITIME()->GetTime().GetCSTR(),
							i_pMemento->GetStock().GetNick(),
							pRelay->GetMessage() );
	ILog::IFACADE()->Chatting( strLog );

}

inline void
Lobby::onInfo( Memento * i_pMemento, PACKET * i_pPacket )
{
	namespace				P = ::Packet::Service::Player;
	Assert( i_pPacket->GetCommand() == P::CN_Info::s_nCode );

	P::CN_Info * pReq		= static_cast<P::CN_Info *>( i_pPacket );
	IPlayer * pPlayer		= i_pMemento->GetRoom()->FindPlayer( pReq->m_nIndex );
	if( pPlayer == NULL )
	{
		return;
	}

	typedef					::LogicObject::Player::Type::E_TEAM
							E_TEAM;

	P::SN_Info * pAck		= ::Packet::Builder::Build<P::SN_Info>();
	pAck->m_nIndex			= pPlayer->GetIndex();
	pAck->m_stRed			= pPlayer->GetMemento()->GetCharacters()[ E_TEAM::RED ];
	pAck->m_stBlue			= pPlayer->GetMemento()->GetCharacters()[ E_TEAM::BLUE ];
	pAck->m_stResult		= * pPlayer->GetResult()->GetTotalResult();

	ICASTER()->Cast( i_pMemento->GetPlayer(), pAck );
}

inline void
Lobby::onQuickChannel( Memento * i_pMemento, PACKET * i_pPacket )
{
	namespace				C = ::Packet::Service::Channel;
	C::CQ_QuickJoin * pReq	= static_cast<C::CQ_QuickJoin *>( i_pPacket );
	C::SA_QuickJoin * pAck	= ::Packet::Builder::Build<C::SA_QuickJoin>();

	IChannel * pChannel		= ISERVER()->Search( pReq->m_byChannelIndex );
	if( pChannel == NULL )
	{
		pAck->m_byResult	= C::SA_QuickJoin::E_RESULT::FAIL_WRONG_CHANNEL;
		ICASTER()->Cast( i_pMemento->GetPlayer(), pAck );
		return;
	}

	if( pChannel->GetMaxUser() == pChannel->GetCurrentUser() )
	{
		pAck->m_byResult	= C::SA_QuickJoin::E_RESULT::FAIL_CHANNEL_FULL;
		ICASTER()->Cast( i_pMemento->GetPlayer(), pAck );
		return;
	}

	pAck->m_byResult		= C::SA_QuickJoin::E_RESULT::SUCCESS;
	pAck->m_nRoomCount		= pChannel->GetRoomCount();
	pAck->m_nUserCount		= pChannel->GetLobby()->GetPlayerCount();
	ICASTER()->Cast( i_pMemento->GetPlayer(), pAck );

	i_pMemento->GetChannel()->GetLobby()->RemovePlayer( i_pMemento->GetPlayer() );
	pChannel->GetLobby()->AddPlayer( i_pMemento->GetPlayer() );
	i_pMemento->SetRoom( pChannel->GetLobby() );
	i_pMemento->SetChannel( pChannel );

}

// ---------------------------------------------------------------------------
//  The record screen's four requests, answered from whichever state the
//  player is in when the transition happens: the lobby, READY, or
//  BUFFROOM with the room screen up. One copy of the switch, reached
//  from each state's default branch.
// ---------------------------------------------------------------------------
CBOOL
Lobby::OnAchievementPacket( Memento * i_pMemento, PACKET * i_pPacket )
{
	namespace				A = ::Packet::Service::Achievement;

	switch( i_pPacket->GetCommand() )
	{
	// 653, 655, 657, 659: four-byte requests with no payload, built at
	// 0x101516b0, 0x101516f0, 0x10151250 and 0x10151bf1 in the deployed
	// client. It does not wait for them and does not pair them with a
	// particular block, so every one of the four is answered with all four
	// blocks in order. The setters on the client write unconditionally, so
	// a second set is harmless; guessing the pairing would not be.
	case A::CQ_RecordBlock1::s_nCode :
	case A::CQ_RecordBlock2::s_nCode :
	case A::CQ_RecordBlock3::s_nCode :
	case A::CQ_RecordBlock4::s_nCode :
	{
		// One line so a run can see the request answered and from which state:
		// the client sends it on a screen transition, and the state is what
		// decides whether anything handled it.
		// No state word: Memento::GetState() returns an IState *, and IState carries
		// no code or name (IState.h), so there is nothing here to print. Which state
		// consumed the request is visible in Event.txt by position; what this line
		// is for is whether the request was answered at all.
		STRING strAck;
		strAck.Printf( "Dev\tAch request %d answered\r\n", i_pPacket->GetCommand() );
		::Dispatcher::ICONSOLE()->Write( strAck );

		::GameServer::Player::Achievement::Cast( i_pMemento->GetPlayer() );
		return TRUE;
	}

	default :
		break;
	}

	return FALSE;
}

CBOOL
Lobby::OnClanPacket( Memento * i_pMemento, PACKET * i_pPacket )
{
	namespace				CL = ::Packet::Service::Clan;
	switch( i_pPacket->GetCommand() )
	{
	case CL::CQ_EnterClanPage::s_nCode :
		this->onClanEnterPage( i_pMemento );
		break;

	case CL::CQ_ExitClanPage::s_nCode :
	case CL::CQ_ExitClanPageFromLobby::s_nCode :
		this->onClanExitPage( i_pMemento, i_pPacket );
		break;

	case CL::CQ_ClanMemberList::s_nCode :
		this->onClanMemberList( i_pMemento );
		break;

	case CL::CQ_CreateClan::s_nCode :
		this->onClanCreate( i_pMemento, i_pPacket );
		break;

	case CL::CQ_ClanLeave::s_nCode :
		this->onClanLeave( i_pMemento, i_pPacket );
		break;

	case CL::CQ_ClanInvite::s_nCode :
		this->onClanInvite( i_pMemento, i_pPacket );
		break;

	case CL::CQ_ClanAccept::s_nCode :
		this->onClanAccept( i_pMemento, i_pPacket );
		break;

	case CL::CQ_ClanEffect::s_nCode :
		this->onClanEffect( i_pMemento, i_pPacket );
		break;

	case CL::CQ_ClanKick::s_nCode :
		this->onClanKick( i_pMemento, i_pPacket );
		break;

	case CL::CQ_ClanMark::s_nCode :
		this->onClanMark( i_pMemento, i_pPacket );
		break;

	case CL::CQ_ClanNameChange::s_nCode :
		this->onClanName( i_pMemento, i_pPacket );
		break;

	case CL::CQ_ClanSearch::s_nCode :
		this->onClanSearch( i_pMemento, i_pPacket );
		break;


	default :
		return FALSE;
	}

	return TRUE;
}

// ===========================================================================
//  The clan page.
//
//  A player is in this state while the channel screen is up, which is the only
//  screen with a Clan button, so every clan request the client makes arrives
//  here. Each packet is documented, with the client address that reads or
//  writes it, in Share/Packet/Service/Clan.h; the sequence is in
//  flows/04-clan.md.
// ===========================================================================
namespace {

// Copies a name the client sent into a packet field, always terminated.
inline void
copyClanText( char * i_strDst, size_t i_nSize, const char * i_strSrc )
{
	if( i_strDst == NULL || i_nSize == 0 )
	{
		return;
	}
	size_t i				= 0;
	if( i_strSrc != NULL )
	{
		for( ; i + 1 < i_nSize && i_strSrc[i] != 0; ++i )
		{
			i_strDst[i]		= i_strSrc[i];
		}
		//
		// the buddy calls carry the resolved player as outputs, because the
		// client only ever names a player by nickname.
		//
		if( nBuddyCode == (int)::GameServer::Buddy::E_QUERY::REQ_ADD
		 || nBuddyCode == (int)::GameServer::Buddy::E_QUERY::REQ_ACCEPT
		 || nBuddyCode == (int)::GameServer::Buddy::E_QUERY::REQ_DEL )
		{
			pBuddyNo		= IQUERY::IRESPONSER()->ReadRawString( i_pQuery, STRING( "@o_target_user_no" ) );
			pBuddyNick		= IQUERY::IRESPONSER()->ReadRawString( i_pQuery, STRING( "@o_target_nick" ) );
		}
		if( nBuddyCode == (int)::GameServer::Buddy::E_QUERY::REQ_ACCEPT )
		{
			nBuddyAccept	= IQUERY::IRESPONSER()->ReadInt( i_pQuery, STRING( "@o_accept" ) );
		}
	}
	i_strDst[i]				= 0;
}

// The builder hands back one shared buffer, so a body has to be cleared before
// it is filled: the previous packet's bytes are still in it. The header (length
// and command) was just written by the builder and must not be touched.
inline void
clearClanBody( void * i_pPacket, size_t i_nSize )
{
	memset( reinterpret_cast<char *>( i_pPacket ) + sizeof( CPacket ), 0, i_nSize - sizeof( CPacket ) );
}

} /* namespace */

// ---------------------------------------------------------------------------
//  One place per clan procedure. Each handler changes the store, answers the
//  client, and then calls one of these so the change is written down. The
//  answer never waits for the database: a stored procedure that fails is a
//  line in the log, not a player left looking at a frozen page.
// ---------------------------------------------------------------------------
typedef					::Dispatcher::IQuery
						CLANQUERY;

static bool
requestClanInfo( Memento * i_pMemento )
{
	typedef				Query::Result
						RESULT;

	INT nInt			= -99;

	try
	{
		CLANQUERY * pQuery = CLANQUERY::IFACTORY()->Create( RESULT::E_CODE::REQ_CLAN_INFO_READ );

		pQuery->GetLog().Printf( "%s\r\n", i_pMemento->GetUserNo().GetCSTR() );

		CLANQUERY::IBUILDER()->Build( pQuery, STRING( "SP_GS_CLAN_INFO_R" ) );
		CLANQUERY::IBUILDER()->Build( pQuery, STRING( "@i_user_no" ), STRING( i_pMemento->GetUserNo().GetCSTR() ), TRUE, 20 );
		CLANQUERY::IBUILDER()->Build( pQuery, STRING( "@o_result_str" ), STRING( "" ), FALSE, 2000 );
		CLANQUERY::IBUILDER()->Build( pQuery, STRING( "@o_sp_rtn" ), nInt, FALSE );

		CLANQUERY::IREQUESTER()->Regist( pQuery, i_pMemento->GetPlayer() );
	}
	catch( ... )
	{
		return false;
	}
	return true;
}

static bool
requestClanCreate( Memento * i_pMemento, const char * i_strName )
{
	typedef				Query::Result
						RESULT;

	INT nInt			= -99;
	INT nClanNo			= 0;

	try
	{
		CLANQUERY * pQuery = CLANQUERY::IFACTORY()->Create( RESULT::E_CODE::REQ_CLAN_CREATE );

		pQuery->GetLog().Printf( "%s\t%s\r\n", i_pMemento->GetUserNo().GetCSTR(), i_strName );

		CLANQUERY::IBUILDER()->Build( pQuery, STRING( "SP_GS_CLAN_C" ) );
		CLANQUERY::IBUILDER()->Build( pQuery, STRING( "@i_user_no" ), STRING( i_pMemento->GetUserNo().GetCSTR() ), TRUE, 20 );
		CLANQUERY::IBUILDER()->Build( pQuery, STRING( "@i_name" ), STRING( i_strName ), TRUE, 20 );
		CLANQUERY::IBUILDER()->Build( pQuery, STRING( "@i_nick" ), STRING( i_pMemento->GetStock().GetNick() ), TRUE, 40 );
		CLANQUERY::IBUILDER()->Build( pQuery, STRING( "@o_clan_no" ), nClanNo, FALSE );
		CLANQUERY::IBUILDER()->Build( pQuery, STRING( "@o_sp_rtn" ), nInt, FALSE );

		CLANQUERY::IREQUESTER()->Regist( pQuery, i_pMemento->GetPlayer() );
	}
	catch( ... )
	{
		return false;
	}
	return true;
}

static bool
requestClanJoin( Memento * i_pMemento, const char * i_strName )
{
	typedef				Query::Result
						RESULT;

	INT nInt			= -99;
	INT nClanNo			= 0;

	try
	{
		CLANQUERY * pQuery = CLANQUERY::IFACTORY()->Create( RESULT::E_CODE::REQ_CLAN_JOIN );

		pQuery->GetLog().Printf( "%s\t%s\r\n", i_pMemento->GetUserNo().GetCSTR(), i_strName );

		CLANQUERY::IBUILDER()->Build( pQuery, STRING( "SP_GS_CLAN_JOIN" ) );
		CLANQUERY::IBUILDER()->Build( pQuery, STRING( "@i_user_no" ), STRING( i_pMemento->GetUserNo().GetCSTR() ), TRUE, 20 );
		CLANQUERY::IBUILDER()->Build( pQuery, STRING( "@i_name" ), STRING( i_strName ), TRUE, 20 );
		CLANQUERY::IBUILDER()->Build( pQuery, STRING( "@o_clan_no" ), nClanNo, FALSE );
		CLANQUERY::IBUILDER()->Build( pQuery, STRING( "@o_sp_rtn" ), nInt, FALSE );

		CLANQUERY::IREQUESTER()->Regist( pQuery, i_pMemento->GetPlayer() );
	}
	catch( ... )
	{
		return false;
	}
	return true;
}

static bool
requestClanLeave( Memento * i_pMemento )
{
	typedef				Query::Result
						RESULT;

	INT nInt			= -99;
	INT nDisbanded		= 0;

	try
	{
		CLANQUERY * pQuery = CLANQUERY::IFACTORY()->Create( RESULT::E_CODE::REQ_CLAN_LEAVE );

		pQuery->GetLog().Printf( "%s\r\n", i_pMemento->GetUserNo().GetCSTR() );

		CLANQUERY::IBUILDER()->Build( pQuery, STRING( "SP_GS_CLAN_LEAVE" ) );
		CLANQUERY::IBUILDER()->Build( pQuery, STRING( "@i_user_no" ), STRING( i_pMemento->GetUserNo().GetCSTR() ), TRUE, 20 );
		CLANQUERY::IBUILDER()->Build( pQuery, STRING( "@o_disbanded" ), nDisbanded, FALSE );
		CLANQUERY::IBUILDER()->Build( pQuery, STRING( "@o_sp_rtn" ), nInt, FALSE );

		CLANQUERY::IREQUESTER()->Regist( pQuery, i_pMemento->GetPlayer() );
	}
	catch( ... )
	{
		return false;
	}
	return true;
}

static bool
requestClanKick( Memento * i_pMemento, const char * i_strTargetUserNo )
{
	typedef				Query::Result
						RESULT;

	INT nInt			= -99;

	try
	{
		CLANQUERY * pQuery = CLANQUERY::IFACTORY()->Create( RESULT::E_CODE::REQ_CLAN_KICK );

		pQuery->GetLog().Printf( "%s\t%s\r\n", i_pMemento->GetUserNo().GetCSTR(), i_strTargetUserNo );

		CLANQUERY::IBUILDER()->Build( pQuery, STRING( "SP_GS_CLAN_KICK_U" ) );
		CLANQUERY::IBUILDER()->Build( pQuery, STRING( "@i_user_no" ), STRING( i_pMemento->GetUserNo().GetCSTR() ), TRUE, 20 );
		CLANQUERY::IBUILDER()->Build( pQuery, STRING( "@i_target_no" ), STRING( i_strTargetUserNo ), TRUE, 20 );
		CLANQUERY::IBUILDER()->Build( pQuery, STRING( "@o_sp_rtn" ), nInt, FALSE );

		CLANQUERY::IREQUESTER()->Regist( pQuery, i_pMemento->GetPlayer() );
	}
	catch( ... )
	{
		return false;
	}
	return true;
}

static bool
requestClanMark( Memento * i_pMemento, unsigned int i_dwBack, unsigned int i_dwBackId,
				 unsigned int i_dwEmblem, unsigned int i_dwEmblemId )
{
	typedef				Query::Result
						RESULT;

	INT nInt			= -99;

	try
	{
		CLANQUERY * pQuery = CLANQUERY::IFACTORY()->Create( RESULT::E_CODE::REQ_CLAN_MARK );

		pQuery->GetLog().Printf( "%s\t%u/%u\t%u/%u\r\n", i_pMemento->GetUserNo().GetCSTR(),
									i_dwBack, i_dwBackId, i_dwEmblem, i_dwEmblemId );

		CLANQUERY::IBUILDER()->Build( pQuery, STRING( "SP_GS_CLAN_MARK_U" ) );
		CLANQUERY::IBUILDER()->Build( pQuery, STRING( "@i_user_no" ), STRING( i_pMemento->GetUserNo().GetCSTR() ), TRUE, 20 );
		CLANQUERY::IBUILDER()->Build( pQuery, STRING( "@i_back" ), static_cast< INT >( i_dwBack ), TRUE );
		CLANQUERY::IBUILDER()->Build( pQuery, STRING( "@i_back_id" ), static_cast< INT >( i_dwBackId ), TRUE );
		CLANQUERY::IBUILDER()->Build( pQuery, STRING( "@i_emblem" ), static_cast< INT >( i_dwEmblem ), TRUE );
		CLANQUERY::IBUILDER()->Build( pQuery, STRING( "@i_emblem_id" ), static_cast< INT >( i_dwEmblemId ), TRUE );
		CLANQUERY::IBUILDER()->Build( pQuery, STRING( "@o_sp_rtn" ), nInt, FALSE );

		CLANQUERY::IREQUESTER()->Regist( pQuery, i_pMemento->GetPlayer() );
	}
	catch( ... )
	{
		return false;
	}
	return true;
}

static bool
requestClanName( Memento * i_pMemento, const char * i_strName )
{
	typedef				Query::Result
						RESULT;

	INT nInt			= -99;

	try
	{
		CLANQUERY * pQuery = CLANQUERY::IFACTORY()->Create( RESULT::E_CODE::REQ_CLAN_NAME );

		pQuery->GetLog().Printf( "%s\t%s\r\n", i_pMemento->GetUserNo().GetCSTR(), i_strName );

		CLANQUERY::IBUILDER()->Build( pQuery, STRING( "SP_GS_CLAN_NAME_U" ) );
		CLANQUERY::IBUILDER()->Build( pQuery, STRING( "@i_user_no" ), STRING( i_pMemento->GetUserNo().GetCSTR() ), TRUE, 20 );
		CLANQUERY::IBUILDER()->Build( pQuery, STRING( "@i_name" ), STRING( i_strName ), TRUE, 20 );
		CLANQUERY::IBUILDER()->Build( pQuery, STRING( "@o_sp_rtn" ), nInt, FALSE );

		CLANQUERY::IREQUESTER()->Regist( pQuery, i_pMemento->GetPlayer() );
	}
	catch( ... )
	{
		return false;
	}
	return true;
}

static bool
requestClanSearch( Memento * i_pMemento, const char * i_strName )
{
	typedef				Query::Result
						RESULT;

	INT nInt			= -99;

	try
	{
		CLANQUERY * pQuery = CLANQUERY::IFACTORY()->Create( RESULT::E_CODE::REQ_CLAN_SEARCH );

		pQuery->GetLog().Printf( "%s\t%s\r\n", i_pMemento->GetUserNo().GetCSTR(), i_strName );

		CLANQUERY::IBUILDER()->Build( pQuery, STRING( "SP_GS_CLAN_SEARCH_R" ) );
		CLANQUERY::IBUILDER()->Build( pQuery, STRING( "@i_user_no" ), STRING( i_pMemento->GetUserNo().GetCSTR() ), TRUE, 20 );
		CLANQUERY::IBUILDER()->Build( pQuery, STRING( "@i_name" ), STRING( i_strName ), TRUE, 20 );
		CLANQUERY::IBUILDER()->Build( pQuery, STRING( "@o_result_str" ), STRING( "" ), FALSE, 2000 );
		CLANQUERY::IBUILDER()->Build( pQuery, STRING( "@o_sp_rtn" ), nInt, FALSE );

		CLANQUERY::IREQUESTER()->Regist( pQuery, i_pMemento->GetPlayer() );
	}
	catch( ... )
	{
		return false;
	}
	return true;
}

inline void
Lobby::onClanEnterPage( Memento * i_pMemento )
{
	namespace				CL = ::Packet::Service::Clan;

	// 539 in, 539 out. The client's receive handler for 539 (0x10156f83) does
	// nothing but switch to the clan screen, so answering it is what opens the
	// page. Nothing else is sent here: the page asks for its content with 647.
	CL::SN_EnterClanPage * pAck = ::Packet::Builder::Build<CL::SN_EnterClanPage>();
	ICASTER()->Cast( i_pMemento->GetPlayer(), pAck );
}

inline void
Lobby::onClanExitPage( Memento * i_pMemento, PACKET * i_pPacket )
{
	// 542 returns the client from screen 7 to screen 1 and 571 from screen 10
	// to screen 1 (handlers 0x10156ceb and 0x10156d0b), so the answer is the
	// same command back with no body.
	char					s_abAck[ sizeof( CPacket ) ];
	CPacket *				pAck = reinterpret_cast<CPacket *>( s_abAck );
	pAck->SetLength( sizeof( CPacket ) );
	pAck->SetCommand( i_pPacket->GetCommand() );
	ICASTER()->Cast( i_pMemento->GetPlayer(), pAck );
}

inline void
Lobby::castClanInfo( Memento * i_pMemento )
{
	// One builder for the page, in Player/Clan/Cast.h: the database answer
	// in NoneResponser::OnClan sends the same 540 and 541 rows through it,
	// so there is only one place the page's fields are filled.
	::GameServer::Player::Clan::CastPage( i_pMemento->GetPlayer() );
}

inline void
Lobby::onClanMemberList( Memento * i_pMemento )
{
	// 647 is the page asking for its content. The page is drawn from the
	// database's answer, not from the store alone, so a server that has just
	// started fills it too: NoneResponser::OnClan::OnInfo sends the 540 and
	// then asks for the member rows. If the query cannot even be issued, the
	// store is sent as it is, because a page that opens empty is better than a
	// page that never opens.
	if( ! requestClanInfo( i_pMemento ) )
	{
		this->castClanInfo( i_pMemento );
	}
}

inline void
Lobby::onClanCreate( Memento * i_pMemento, PACKET * i_pPacket )
{
	namespace				CL = ::Packet::Service::Clan;
	CL::CQ_CreateClan *		pReq = static_cast<CL::CQ_CreateClan *>( i_pPacket );

	char					strName[ sizeof( pReq->m_szName ) ];
	copyClanText( strName, sizeof( strName ), pReq->m_szName );

	std::string strUserNo( i_pMemento->GetUserNo().GetCSTR() );
	const char *			strNick = i_pMemento->GetStock().GetNick();
	const size_t			nLength = strlen( strName );
	unsigned char			byResult = 1;

	// The client checks these rules itself before it sends anything (four to
	// sixteen characters, no spaces, one clan per player), so a request that
	// breaks one did not come from its own create dialog and is refused.
	if( ::GameServer::Clan::REGISTRY()->FindByUser( strUserNo ) != NULL )
	{
		byResult			= 1;
	}
	else if( nLength < 4 || nLength > 16 )
	{
		byResult			= 1;
	}
	else if( ::GameServer::Clan::REGISTRY()->Find( strName ) != NULL )
	{
		byResult			= 1;
	}
	else if( ::GameServer::Clan::REGISTRY()->Create( strName, strUserNo, strNick ) == NULL )
	{
		byResult			= 1;
	}
	else
	{
		byResult			= 0;
	}

	if( byResult == 0 )
	{
		requestClanCreate( i_pMemento, strName );
	}

	CL::SN_ClanCreateResult * pAck = ::Packet::Builder::Build<CL::SN_ClanCreateResult>();
	clearClanBody( pAck, sizeof( CL::SN_ClanCreateResult ) );
	pAck->m_byResult		= byResult;
	copyClanText( pAck->m_szClan, sizeof( pAck->m_szClan ), byResult == 0 ? strName : "" );
	ICASTER()->Cast( i_pMemento->GetPlayer(), pAck );

	if( byResult == 0 )
	{
		// The page is still showing an empty clan: send the new one and its one
		// member so it fills without waiting for another request.
		this->castClanInfo( i_pMemento );
	}
}

inline void
Lobby::onClanLeave( Memento * i_pMemento, PACKET * i_pPacket )
{
	namespace				CL = ::Packet::Service::Clan;
	CL::CQ_ClanLeave *		pReq = static_cast<CL::CQ_ClanLeave *>( i_pPacket );

	std::string strUserNo( i_pMemento->GetUserNo().GetCSTR() );
	::GameServer::Clan::RECORD *			pClan = ::GameServer::Clan::REGISTRY()->FindByUser( strUserNo );
	bool					bDisbanded = false;
	unsigned char			byResult = 2;

	if( pClan == NULL )
	{
		byResult			= 1;		// "You are not a member of any clan."
	}
	else if( pClan->strName != std::string( pReq->m_szClan ) )
	{
		// The name in the packet is not the clan this player is in: refuse
		// rather than remove him from a clan he did not name.
		byResult			= 2;
	}
	else if( ::GameServer::Clan::REGISTRY()->Leave( strUserNo, & bDisbanded ) )
	{
		byResult			= 0;
	}

	if( byResult == 0 )
	{
		requestClanLeave( i_pMemento );
	}

	CL::SN_ClanLeaveResult * pAck = ::Packet::Builder::Build<CL::SN_ClanLeaveResult>();
	clearClanBody( pAck, sizeof( CL::SN_ClanLeaveResult ) );
	pAck->m_byResult		= byResult;
	pAck->m_byDisbanded		= bDisbanded ? 1 : 0;
	ICASTER()->Cast( i_pMemento->GetPlayer(), pAck );
}

inline void
Lobby::onClanInvite( Memento * i_pMemento, PACKET * i_pPacket )
{
	namespace				CL = ::Packet::Service::Clan;
	CL::CQ_ClanInvite *		pReq = static_cast<CL::CQ_ClanInvite *>( i_pPacket );

	std::string strUserNo( i_pMemento->GetUserNo().GetCSTR() );
	::GameServer::Clan::RECORD *			pClan = ::GameServer::Clan::REGISTRY()->FindByUser( strUserNo );
	if( pClan == NULL )
	{
		return;		// "You must be in a clan to invite players."
	}
	if( pClan->strName != std::string( pReq->m_szClan ) )
	{
		return;
	}

	typedef					IPlayer::IContainer::NICK
							NICK;
	IPlayer *				pTarget = IPlayer::ICONTAINER()->Find( NICK( pReq->m_szInvitee ) );
	if( pTarget == NULL || pTarget == i_pMemento->GetPlayer() )
	{
		return;		// "You cannot invite yourself to your clan."
	}

	std::string strTargetNo( pTarget->GetMemento()->GetUserNo().GetCSTR() );
	if( ::GameServer::Clan::REGISTRY()->FindByUser( strTargetNo ) != NULL )
	{
		return;		// "That player is already in a clan."
	}

	// 545 goes to the invited player and opens the invitation dialog there.
	CL::SN_ClanInviteNotice * pNotice = ::Packet::Builder::Build<CL::SN_ClanInviteNotice>();
	clearClanBody( pNotice, sizeof( CL::SN_ClanInviteNotice ) );
	pNotice->m_byResult		= 0;
	copyClanText( pNotice->m_szClan, sizeof( pNotice->m_szClan ), pClan->strName.c_str() );
	copyClanText( pNotice->m_szInviter, sizeof( pNotice->m_szInviter ), i_pMemento->GetStock().GetNick() );
	ICASTER()->Cast( pTarget, pNotice );
}

inline void
Lobby::onClanAccept( Memento * i_pMemento, PACKET * i_pPacket )
{
	namespace				CL = ::Packet::Service::Clan;
	CL::CQ_ClanAccept *		pReq = static_cast<CL::CQ_ClanAccept *>( i_pPacket );

	char					strClan[ sizeof( pReq->m_szClan ) ];
	copyClanText( strClan, sizeof( strClan ), pReq->m_szClan );

	std::string strUserNo( i_pMemento->GetUserNo().GetCSTR() );
	const char *			strNick = i_pMemento->GetStock().GetNick();

	if( ! ::GameServer::Clan::REGISTRY()->Join( strClan, strUserNo, strNick ) )
	{
		return;
	}

	::GameServer::Clan::RECORD *			pClan = ::GameServer::Clan::REGISTRY()->FindByUser( strUserNo );
	if( pClan == NULL )
	{
		return;
	}

	// "%s has joined the clan" to everyone in the clan who is online.
	for( size_t i = 0; i < pClan->members.size(); ++i )
	{
		typedef				IPlayer::IContainer::USERNO
							USERNO;
		IPlayer *			pMember = IPlayer::ICONTAINER()->FindUserNo( USERNO( pClan->members[i].strUserNo.c_str() ) );
		if( pMember == NULL )
		{
			continue;
		}
		CL::SN_ClanMemberJoined * pNotice = ::Packet::Builder::Build<CL::SN_ClanMemberJoined>();
		clearClanBody( pNotice, sizeof( CL::SN_ClanMemberJoined ) );
		copyClanText( pNotice->m_szNick, sizeof( pNotice->m_szNick ), strNick );
		ICASTER()->Cast( pMember, pNotice );
	}

	requestClanJoin( i_pMemento, strClan );

	this->castClanInfo( i_pMemento );
}

inline void
Lobby::onClanEffect( Memento * i_pMemento, PACKET * i_pPacket )
{
	namespace				CL = ::Packet::Service::Clan;
	CL::CQ_ClanEffect *		pReq = static_cast<CL::CQ_ClanEffect *>( i_pPacket );

	// The effect is a shop item the client already owns; this server has no
	// clan effect table yet, so the request is acknowledged and nothing is
	// changed. The client shows "Clan Effect #%d has been applied to your
	// account!" on result 0 and "Failed to apply Clan Effect." on any other.
	CL::SN_ClanEffectResult * pAck = ::Packet::Builder::Build<CL::SN_ClanEffectResult>();
	clearClanBody( pAck, sizeof( CL::SN_ClanEffectResult ) );
	pAck->m_byResult		= 0;
	pAck->m_dwEffect		= pReq->m_dwEffect;
	ICASTER()->Cast( i_pMemento->GetPlayer(), pAck );
}

inline void
Lobby::onClanKick( Memento * i_pMemento, PACKET * i_pPacket )
{
	namespace				CL = ::Packet::Service::Clan;
	CL::CQ_ClanKick *		pReq = static_cast<CL::CQ_ClanKick *>( i_pPacket );

	char					strNick[ sizeof( pReq->m_szNick ) ];
	copyClanText( strNick, sizeof( strNick ), pReq->m_szNick );

	std::string strUserNo( i_pMemento->GetUserNo().GetCSTR() );

	// SP_GS_CLAN_KICK_U wants the account and the packet carries the nick, so
	// the target is looked up in the store before the row is removed.
	std::string strTargetNo;
	::GameServer::Clan::RECORD *			pClan = ::GameServer::Clan::REGISTRY()->FindByUser( strUserNo );
	if( pClan != NULL )
	{
		for( size_t i = 0; i < pClan->members.size(); ++i )
		{
			if( pClan->members[i].strNick == strNick )
			{
				strTargetNo	= pClan->members[i].strUserNo;
				break;
			}
		}
	}

	const unsigned char		byResult = ::GameServer::Clan::REGISTRY()->Kick( strUserNo, strNick );

	// On 0 the member is out: the player who was kicked is told with the +5
	// flag set, which is the branch that prints "You have been kicked out of
	// the clan." (0x1015d556), and the kicker gets result 0, which prints
	// "[%s] has been kicked out of the clan." (0x1015d7bb).
	if( byResult == 0 )
	{
		typedef				IPlayer::IContainer::NICK
							NICK;
		IPlayer *			pTarget = IPlayer::ICONTAINER()->Find( NICK( strNick ) );
		if( pTarget != NULL )
		{
			CL::SN_ClanKickResult * pKicked = ::Packet::Builder::Build<CL::SN_ClanKickResult>();
			clearClanBody( pKicked, sizeof( CL::SN_ClanKickResult ) );
			pKicked->m_byResult		= 0;
			pKicked->m_byKicked		= 1;
			copyClanText( pKicked->m_szNick, sizeof( pKicked->m_szNick ), strNick );
			ICASTER()->Cast( pTarget, pKicked );
		}
	}

	CL::SN_ClanKickResult * pAck = ::Packet::Builder::Build<CL::SN_ClanKickResult>();
	clearClanBody( pAck, sizeof( CL::SN_ClanKickResult ) );
	pAck->m_byResult		= byResult;
	pAck->m_byKicked		= 0;
	copyClanText( pAck->m_szNick, sizeof( pAck->m_szNick ), byResult == 0 ? strNick : "" );
	ICASTER()->Cast( i_pMemento->GetPlayer(), pAck );

	if( byResult == 0 && ! strTargetNo.empty() )
	{
		requestClanKick( i_pMemento, strTargetNo.c_str() );
	}
}

inline void
Lobby::onClanMark( Memento * i_pMemento, PACKET * i_pPacket )
{
	namespace				CL = ::Packet::Service::Clan;
	CL::CQ_ClanMark *		pReq = static_cast<CL::CQ_ClanMark *>( i_pPacket );

	std::string strUserNo( i_pMemento->GetUserNo().GetCSTR() );
	if( ! ::GameServer::Clan::REGISTRY()->SetMark( strUserNo, pReq->m_dwBack, pReq->m_dwBackId, pReq->m_dwEmblem, pReq->m_dwEmblemId ) )
	{
		// The client's four mark results (1 to 3) are not pinned down, so a
		// refusal says nothing rather than claiming a reason it cannot know.
		return;
	}

	requestClanMark( i_pMemento, pReq->m_dwBack, pReq->m_dwBackId, pReq->m_dwEmblem, pReq->m_dwEmblemId );

	CL::SN_ClanMarkResult * pAck = ::Packet::Builder::Build<CL::SN_ClanMarkResult>();
	clearClanBody( pAck, sizeof( CL::SN_ClanMarkResult ) );
	pAck->m_byResult		= 0;
	pAck->m_dwBack			= pReq->m_dwBack;
	pAck->m_dwBackId		= pReq->m_dwBackId;
	pAck->m_dwEmblem		= pReq->m_dwEmblem;
	pAck->m_dwEmblemId		= pReq->m_dwEmblemId;
	ICASTER()->Cast( i_pMemento->GetPlayer(), pAck );
}

inline void
Lobby::onClanName( Memento * i_pMemento, PACKET * i_pPacket )
{
	namespace				CL = ::Packet::Service::Clan;
	CL::CQ_ClanNameChange * pReq = static_cast<CL::CQ_ClanNameChange *>( i_pPacket );

	char					strName[ sizeof( pReq->m_szName ) ];
	copyClanText( strName, sizeof( strName ), pReq->m_szName );

	std::string strUserNo( i_pMemento->GetUserNo().GetCSTR() );
	if( ! ::GameServer::Clan::REGISTRY()->Rename( strUserNo, strName ) )
	{
		// Same reasoning as the mark: 673's failure codes are not pinned down.
		return;
	}

	requestClanName( i_pMemento, strName );

	CL::SN_ClanNameResult * pAck = ::Packet::Builder::Build<CL::SN_ClanNameResult>();
	clearClanBody( pAck, sizeof( CL::SN_ClanNameResult ) );
	pAck->m_byResult		= 0;
	copyClanText( pAck->m_szClan, sizeof( pAck->m_szClan ), strName );
	ICASTER()->Cast( i_pMemento->GetPlayer(), pAck );

	this->castClanInfo( i_pMemento );
}

inline void
Lobby::onClanSearch( Memento * i_pMemento, PACKET * i_pPacket )
{
	namespace				CL = ::Packet::Service::Clan;
	CL::CQ_ClanSearch *		pReq = static_cast<CL::CQ_ClanSearch *>( i_pPacket );

	char					strName[ sizeof( pReq->m_szName ) ];
	copyClanText( strName, sizeof( strName ), pReq->m_szName );

	// The answer is the database's: NoneResponser::OnClan::OnSearch sends the
	// 585, found or not found. If the query cannot be issued the store answers
	// instead, so a server without a database still says something.
	if( ! requestClanSearch( i_pMemento, strName ) )
	{
		::GameServer::Clan::RECORD *		pClan = ::GameServer::Clan::REGISTRY()->Find( strName );
		::GameServer::Player::Clan::CastSearchResult( i_pMemento->GetPlayer(), pClan,
														pClan != NULL ? static_cast< unsigned int >( pClan->members.size() ) : 0 );
	}
}



// ---------------------------------------------------------------------------
//  The shop.
//
//  Read from SAREVO/game/CShell.dll, md5 5467eece716992ec2b609c45b88ea035:
//  the client asks with 700, is allowed in by 702, and takes the catalogue as
//  587 (the count), one 588 per row, then 589. It applies the list only at 589
//  and only when the number of records matches the count it was given, so the
//  count and the rows are built from one array here and both numbers are
//  logged.
// ---------------------------------------------------------------------------
CBOOL
Lobby::OnItemPacket( Memento * i_pMemento, PACKET * i_pPacket )
{
	namespace				I = ::Packet::Service::Item;

	switch( i_pPacket->GetCommand() )
	{
	case I::CN_EnterShop::s_nCode :
		this->onEnterShop( i_pMemento );
		return TRUE;

	case I::CN_ExitShop::s_nCode :
		this->onExitShop( i_pMemento, i_pPacket );
		return TRUE;

	case I::CQ_Buy::s_nCode :
		this->onBuyItem( i_pMemento, i_pPacket );
		return TRUE;

	default :
		break;
	}

	return FALSE;
}

void
Lobby::onEnterShop( Memento * i_pMemento )
{
	namespace				I = ::Packet::Service::Item;

	ShopList::EnsureLoaded();

	// 702 first. Without it the client never leaves the main screen, whatever
	// the catalogue says.
	I::SN_EnterShop *		pEnter = ::Packet::Builder::Build< I::SN_EnterShop >();
	pEnter->m_byPad[ 0 ]	= 0;
	pEnter->m_byPad[ 1 ]	= 0;
	ICASTER()->Cast( i_pMemento->GetPlayer(), pEnter );

	const int				nRows = ShopList::GetRowCount();

	// The count in 587 is the number of 588 records that follow. Both come
	// from the same array, so they agree by construction; the assertion and
	// the log line are there so a run can read the two numbers side by side
	// instead of inferring them.
	I::SN_ShopCount *		pCount = ::Packet::Builder::Build< I::SN_ShopCount >();
	pCount->m_nCount		= nRows;
	ICASTER()->Cast( i_pMemento->GetPlayer(), pCount );

	int						nSent = 0;

	for( int i = 0; i < nRows; i++ )
	{
		const ShopList::Row *	pRow = ShopList::GetRow( i );
		if( pRow == NULL )
		{
			continue;
		}

		I::SN_ShopItem *	pItem = ::Packet::Builder::Build< I::SN_ShopItem >();
		pItem->m_byClass1		= static_cast< unsigned char >( pRow->cClass1 );
		pItem->m_byClass2A		= static_cast< unsigned char >( pRow->szClass2[ 0 ] );
		pItem->m_byClass2B		= static_cast< unsigned char >( pRow->szClass2[ 1 ] );
		pItem->m_byPad7			= 0;
		pItem->m_nItemIndex		= pRow->nItemIndex;
		pItem->m_nPeriod		= pRow->nPeriod;
		pItem->m_byDefault		= pRow->bDefault ? 1 : 0;
		pItem->m_byOnSale		= pRow->bOnSale ? 1 : 0;
		pItem->m_byPad12[ 0 ]	= 0;
		pItem->m_byPad12[ 1 ]	= 0;
		pItem->m_nPrice			= pRow->nPrice;
		pItem->m_nSort			= pRow->nSort;
		pItem->m_nUnknown1C		= 0;
		pItem->m_nUnknown20		= 0;

		ICASTER()->Cast( i_pMemento->GetPlayer(), pItem );
		nSent++;
	}

	const bool				bMatch = ( nSent == nRows );

	// 589 is what makes the client apply the list. It goes out only when the
	// count and the records agree: a mismatched stream applies nothing, which
	// looks exactly like a server that said nothing at all.
	if( bMatch == true )
	{
		I::SN_ShopEnd *		pEnd = ::Packet::Builder::Build< I::SN_ShopEnd >();
		pEnd->m_byPad[ 0 ]	= 0;
		pEnd->m_byPad[ 1 ]	= 0;
		ICASTER()->Cast( i_pMemento->GetPlayer(), pEnd );
	}

	// The count and the records must agree or 589 is withheld. That is a
// runtime fact, so it cannot be aSsErT - that macro is a compile-time
// typedef assert, and it does not compile against a bool. A mismatch is
// already visible in the log line below (end=0, declared != sent); this
// line makes it impossible to miss when reading the run.
if( bMatch == false )
{
	STRING strWarn;
	strWarn.Printf( "Shop\tMISMATCH user=%s declared=%d sent=%d - 589 withheld\r\n",
					i_pMemento->GetUserNo().GetCSTR(), nRows, nSent );
	::Dispatcher::ICONSOLE()->Write( strWarn );
}

	STRING					strLog;
	strLog.Printf( "Shop\tenter user=%s path=%s declared=%d sent=%d end=%d dropped=%d error=%s\r\n",
				   i_pMemento->GetUserNo().GetCSTR(),
				   ShopList::GetPath(),
				   nRows, nSent, bMatch ? 1 : 0,
				   ShopList::GetDroppedCount(),
				   ShopList::GetLoadError()[ 0 ] != '\0' ? ShopList::GetLoadError() : "none" );
	::Dispatcher::ICONSOLE()->Write( strLog );

	for( int i = 0; i < ShopList::GetErrorCount(); i++ )
	{
		STRING				strDrop;
		strDrop.Printf( "Shop\tdrop %s\r\n", ShopList::GetError( i ) );
		::Dispatcher::ICONSOLE()->Write( strDrop );
	}
}

void
Lobby::onExitShop( Memento * i_pMemento, PACKET * i_pPacket )
{
	namespace				I = ::Packet::Service::Item;

	I::CN_ExitShop *		pReq = static_cast< I::CN_ExitShop * >( i_pPacket );
	::LogicObject::Player::Result * pResult = i_pMemento->GetPlayer()->GetResult()->GetTotalResult();

	// The client stays on the shop screen until this arrives, whatever its
	// result, so it goes out even when the catalogue was empty. Cash stays 0:
	// this server has no cash balance yet.
	I::SN_ExitShop *		pAck = ::Packet::Builder::Build< I::SN_ExitShop >();
	pAck->m_byResult		= static_cast< unsigned char >( I::SN_ExitShop::SUCCESS );
	pAck->m_byPad4[ 0 ]		= 0;
	pAck->m_byPad4[ 1 ]		= 0;
	pAck->m_byPad4[ 2 ]		= 0;
	pAck->m_llMoney			= pResult->m_llMoney;
	pAck->m_llCash			= 0;
	pAck->m_byReturnScreen	= pReq->m_byReturnScreen;
	pAck->m_byPad19[ 0 ]	= 0;
	pAck->m_byPad19[ 1 ]	= 0;
	pAck->m_byPad19[ 2 ]	= 0;
	ICASTER()->Cast( i_pMemento->GetPlayer(), pAck );

	STRING					strLog;
	strLog.Printf( "Shop\texit user=%s result=%d money=%I64d return=%d\r\n",
				   i_pMemento->GetUserNo().GetCSTR(),
				   static_cast< int >( pAck->m_byResult ),
				   pResult->m_llMoney,
				   static_cast< int >( pReq->m_byReturnScreen ) );
	::Dispatcher::ICONSOLE()->Write( strLog );
}


// ---------------------------------------------------------------------------
//  707 CQ_Buy - a purchase. The client sends back the row it was shown, and
//  it sits on "Purchasing [item] ..." until 708 arrives, so every path here
//  answers: a refusal the client can read is better than a silence it cannot.
//
//  The sale is made against the catalogue row, not against the price in the
//  request. A request naming a row that was never sent, or a period the row
//  does not sell, is refused as not exist.
// ---------------------------------------------------------------------------
void
Lobby::onBuyItem( Memento * i_pMemento, PACKET * i_pPacket )
{
	namespace				I = ::Packet::Service::Item;

	I::CQ_Buy *				pReq = static_cast< I::CQ_Buy * >( i_pPacket );
	::LogicObject::Player::Result * pResult = i_pMemento->GetPlayer()->GetResult()->GetTotalResult();

	ShopList::EnsureLoaded();

	const char				cClass1		= ShopList::Upper( static_cast< char >( pReq->m_byClass1 ) );
	const char				cClass2A	= ShopList::Upper( static_cast< char >( pReq->m_stClass2[ 0 ] ) );
	const char				cClass2B	= ShopList::Upper( static_cast< char >( pReq->m_stClass2[ 1 ] ) );
	const int				nIndex		= static_cast< int >( pReq->m_nIndex );

	const ShopList::Row *	pFound		= NULL;

	for( int i = 0; i < ShopList::GetRowCount(); i++ )
	{
		const ShopList::Row * pRow = ShopList::GetRow( i );
		if( pRow == NULL )
		{
			continue;
		}
		if( ShopList::Upper( pRow->cClass1 ) != cClass1 )
		{
			continue;
		}
		if( ShopList::Upper( pRow->szClass2[ 0 ] ) != cClass2A ||
			ShopList::Upper( pRow->szClass2[ 1 ] ) != cClass2B )
		{
			continue;
		}
		if( pRow->nItemIndex != nIndex || pRow->nPeriod != pReq->m_nPeriod )
		{
			continue;
		}
		pFound = pRow;
		break;
	}

	I::SA_Buy::E_RESULT		eResult		= I::SA_Buy::FAIL_NOT_EXIST;
	const char *			szWhy		= "no such row in the catalogue";
	__int64					llPrice		= 0;

	if( pFound != NULL )
	{
		llPrice							= static_cast< __int64 >( pFound->nPrice );

		if( pFound->bOnSale == false )
		{
			eResult						= I::SA_Buy::FAIL_NOT_EXIST;
			szWhy						= "row is not for sale";
		}
		else if( pResult->m_llMoney < llPrice )
		{
			eResult						= I::SA_Buy::FAIL_DEFICIT;
			szWhy						= "not enough money";
		}
		else
		{
			pResult->m_llMoney			-= llPrice;
			eResult						= I::SA_Buy::SUCCESS;
			szWhy						= "sold";
		}
	}

	I::SA_Buy *				pAck = ::Packet::Builder::Build< I::SA_Buy >();
	pAck->m_byResult		= static_cast< unsigned char >( eResult );
	pAck->m_byPad4[ 0 ]		= 0;
	pAck->m_byPad4[ 1 ]		= 0;
	pAck->m_byPad4[ 2 ]		= 0;
	pAck->m_llMoney			= pResult->m_llMoney;
	pAck->m_llCash			= 0;
	ICASTER()->Cast( i_pMemento->GetPlayer(), pAck );

	STRING					strLog;
	strLog.Printf( "Shop\tbuy user=%s class=%c|%c%c idx=%d period=%d price=%I64d result=%d money=%I64d why=%s\r\n",
				   i_pMemento->GetUserNo().GetCSTR(),
				   cClass1, cClass2A, cClass2B,
				   nIndex, pReq->m_nPeriod, llPrice,
				   static_cast< int >( eResult ), pResult->m_llMoney, szWhy );
	::Dispatcher::ICONSOLE()->Write( strLog );
}


//
// ---- friends ---------------------------------------------------------------
//
// The revo client's friend protocol is in Share/Packet/Service/Buddy.h, with
// the client address behind every field. The short version:
//
//   561  client -> server   add by nickname
//   564  client -> server   answer to an invite, 1 accept, 0 decline
//   566  client -> server   remove by nickname
//   560  server -> client   empty the list
//   525  server -> client   one friend record
//   562  server -> client   "wants to add you as a Buddy"
//   563  server -> client   result of an add
//   565  server -> client   a friend changed, or an invite was declined
//   567  server -> client   result of a remove
//
// Presence is not stored. It is read from the player container when a record
// is sent, so a friend is online exactly when he is connected, and the list is
// right even after a restart.
//
// The client never asks for the list: it has no message for it. 560 and the
// 525 rows are pushed by Ready::onJoin once the player is in the lobby.
//

IPlayer *
Lobby::findBuddyPlayer( const char * i_strUserNo )
{
	typedef					String< ::LogicObject::Player::Type::s_nUserNo >
							USERNO;

	if( i_strUserNo == NULL || i_strUserNo[ 0 ] == '\0' )
	{
		return NULL;
	}
	return IPlayer::ICONTAINER()->FindUserNo( USERNO( i_strUserNo ) );
}

bool
Lobby::isBuddyOnline( const char * i_strUserNo )
{
	return ( this->findBuddyPlayer( i_strUserNo ) != NULL );
}

//
// The fields the client reads into its friend entry but never names are sent
// as zero, not filled with a guess. See Buddy.h.
//
void
Lobby::clearBuddyUnknowns( ::Packet::Service::Buddy::SN_Buddy * io_pRow )
{
	int						i;

	io_pRow->m_byPad0[ 0 ]	= 0;
	io_pRow->m_byPad0[ 1 ]	= 0;
	io_pRow->m_nField38		= 0;
	io_pRow->m_nField3c		= 0;
	io_pRow->m_nField40		= 0;
	io_pRow->m_nField44		= 0;
	io_pRow->m_nField48		= 0;
	io_pRow->m_nField4c		= 0;
	for( i = 0; i < (int)sizeof( io_pRow->m_strClan ); i++ )
	{
		io_pRow->m_strClan[ i ]	= 0;
	}
	io_pRow->m_byPad1		= 0;
	io_pRow->m_byFlag		= 0;
	io_pRow->m_byTail[ 0 ]	= 0;
	io_pRow->m_byTail[ 1 ]	= 0;
}

void
Lobby::sendBuddyResult( IPlayer * i_pPlayer, unsigned char i_byResult, const char * i_strName )
{
	namespace				B = ::Packet::Service::Buddy;

	B::SN_AddResult * pAck	= ::Packet::Builder::Build< B::SN_AddResult >();
	pAck->m_byResult		= i_byResult;
	::GameServer::Buddy::CopyField( pAck->m_strName, i_strName, B::s_nNameLen );

	ICASTER()->Cast( i_pPlayer, pAck );
}

void
Lobby::sendBuddyInvite( IPlayer * i_pPlayer, const char * i_strName )
{
	namespace				B = ::Packet::Service::Buddy;

	B::SN_Invite * pNoti	= ::Packet::Builder::Build< B::SN_Invite >();
	::GameServer::Buddy::CopyField( pNoti->m_strName, i_strName, B::s_nNameLen );

	ICASTER()->Cast( i_pPlayer, pNoti );
}

void
Lobby::sendBuddyStatus( IPlayer * i_pPlayer, const char * i_strName, int i_nResult, int i_nIndex, unsigned short i_nStatus )
{
	namespace				B = ::Packet::Service::Buddy;

	B::SN_BuddyStatus * pNoti = ::Packet::Builder::Build< B::SN_BuddyStatus >();
	pNoti->m_nResult		= i_nResult;
	pNoti->m_nIndex			= i_nIndex;
	pNoti->m_nStatus		= i_nStatus;
	pNoti->m_byPad0[ 0 ]	= 0;
	pNoti->m_byPad0[ 1 ]	= 0;
	::GameServer::Buddy::CopyField( pNoti->m_strName, i_strName, B::s_nNameLen );

	ICASTER()->Cast( i_pPlayer, pNoti );
}

void
Lobby::sendBuddyRemoveResult( IPlayer * i_pPlayer, unsigned char i_byResult, const char * i_strName )
{
	namespace				B = ::Packet::Service::Buddy;

	B::SN_RemoveResult * pAck = ::Packet::Builder::Build< B::SN_RemoveResult >();
	int						i;

	pAck->m_byResult		= i_byResult;
	for( i = 0; i < (int)sizeof( pAck->m_byPad0 ); i++ )
	{
		pAck->m_byPad0[ i ]	= 0;
	}
	::GameServer::Buddy::CopyField( pAck->m_strName, i_strName, B::s_nNameLen );

	ICASTER()->Cast( i_pPlayer, pAck );
}

void
Lobby::sendBuddyList( Memento * i_pMemento, const char * i_pRows )
{
	namespace				B = ::Packet::Service::Buddy;
	namespace				F = ::GameServer::Buddy;

	F::Friend				stFriends[ F::s_nMaxFriends ];
	int						nCount;
	int						i;

	nCount					= F::ParseRows( i_pRows, stFriends, F::s_nMaxFriends );

	B::SN_ListReset * pReset = ::Packet::Builder::Build< B::SN_ListReset >();
	ICASTER()->Cast( i_pMemento->GetPlayer(), pReset );

	for( i = 0; i < nCount; i++ )
	{
		B::SN_Buddy * pRow	= ::Packet::Builder::Build< B::SN_Buddy >();

		pRow->m_nResult		= 0;
		pRow->m_nIndex		= i;
		pRow->m_nStatus		= this->isBuddyOnline( stFriends[ i ].szUserNo ) ? 1 : 0;
		F::CopyField( pRow->m_strName, stFriends[ i ].szNick, B::s_nNameLen );
		this->clearBuddyUnknowns( pRow );

		ICASTER()->Cast( i_pMemento->GetPlayer(), pRow );
	}
}

void
Lobby::notifyBuddyPresence( Memento * i_pMemento, const char * i_pRows, unsigned short i_nStatus )
{
	namespace				F = ::GameServer::Buddy;

	F::Friend				stList[ F::s_nMaxFriends ];
	int						nCount;
	int						i;

	STRING					strMine( i_pMemento->GetStock().GetNick() );

	nCount					= F::ParseRows( i_pRows, stList, F::s_nMaxFriends );

	for( i = 0; i < nCount; i++ )
	{
		IPlayer * pTarget	= this->findBuddyPlayer( stList[ i ].szUserNo );
		if( pTarget == NULL )
		{
			continue;
		}
		this->sendBuddyStatus( pTarget, strMine.GetCSTR(), 0, 0, i_nStatus );
	}
}

//
// Ask the database for the list and for the players who have this one as a
// friend. Both are answered in onBuddyResponse.
//
void
Lobby::onBuddySync( Memento * i_pMemento )
{
	namespace				E = ::GameServer::Buddy::E_QUERY;

	try
	{
		IQUERY * pQuery		= IQUERY::IFACTORY()->Create( E::REQ_LIST );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "SP_GS_BUDDY_LIST_R" ) );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@i_user_no" ), STRING( i_pMemento->GetUserNo().GetCSTR() ), TRUE, 20 );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_result_str" ), STRING( "" ), FALSE, 8000 );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_sp_rtn" ), 0, FALSE );

		IQUERY::IREQUESTER()->Regist( pQuery, i_pMemento->GetPlayer() );
	}
	catch( ... )
	{
	}

	try
	{
		IQUERY * pQuery		= IQUERY::IFACTORY()->Create( E::REQ_WATCH );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "SP_GS_BUDDY_WATCH_R" ) );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@i_user_no" ), STRING( i_pMemento->GetUserNo().GetCSTR() ), TRUE, 20 );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_result_str" ), STRING( "" ), FALSE, 8000 );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_sp_rtn" ), 0, FALSE );

		IQUERY::IREQUESTER()->Regist( pQuery, i_pMemento->GetPlayer() );
	}
	catch( ... )
	{
	}
}

//
// The player is leaving. Provider::LogoutProcess calls this, which is the one
// place every state's OnClose funnels through, so a player who quits from a
// match tells his friends exactly like one who quits from the lobby.
//
// No query here: who has this player as a friend was cached when he came
// online, and a query started while the session is torn down has no state left
// to answer into.
//
void
Lobby::onBuddyOffline( Memento * i_pMemento )
{
	namespace				P = ::GameServer::Buddy;

	P::Watcher				stWatchers[ P::s_nMaxFriends ];
	STRING					strMine( i_pMemento->GetStock().GetNick() );
	const char *			pMine	= strMine.GetCSTR();
	const char *			pUserNo	= i_pMemento->GetUserNo().GetCSTR();
	int						nCount;
	int						i;

	nCount					= P::GetWatchers( pUserNo, stWatchers, P::s_nMaxFriends );

	for( i = 0; i < nCount; i++ )
	{
		IPlayer * pTarget	= this->findBuddyPlayer( stWatchers[ i ].szOwner );
		if( pTarget == NULL )
		{
			continue;
		}
		this->sendBuddyStatus( pTarget, pMine, 0, 0, 0 );
	}

	P::ClearWatchers( pUserNo );
}

//
// 561. The client sends a nickname; the database resolves it, so the server
// never has to guess a user number from a name.
//
void
Lobby::onBuddyAdd( Memento * i_pMemento, PACKET * i_pPacket )
{
	namespace				B = ::Packet::Service::Buddy;
	namespace				E = ::GameServer::Buddy::E_QUERY;

	char					szName[ B::s_nNameLen ];
	STRING					strMine( i_pMemento->GetStock().GetNick() );

	B::CopyName( i_pPacket, szName, sizeof( szName ) );
	if( szName[ 0 ] == '\0' )
	{
		return;
	}
	if( strcmp( szName, strMine.GetCSTR() ) == 0 )
	{
		return;
	}

	try
	{
		IQUERY * pQuery		= IQUERY::IFACTORY()->Create( E::REQ_ADD );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "SP_GS_BUDDY_ADD" ) );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@i_user_no" ), STRING( i_pMemento->GetUserNo().GetCSTR() ), TRUE, 20 );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@i_nick" ), STRING( szName ), TRUE, 40 );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_target_user_no" ), STRING( "" ), FALSE, 20 );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_target_nick" ), STRING( "" ), FALSE, 40 );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_sp_rtn" ), 0, FALSE );

		IQUERY::IREQUESTER()->Regist( pQuery, i_pMemento->GetPlayer() );
	}
	catch( ... )
	{
		//
		// "Error: Failed to send Buddy request."
		//
		this->sendBuddyResult( i_pMemento->GetPlayer(), 8, szName );
	}
}

//
// 564. The answer to the popup the client showed on 562.
//
void
Lobby::onBuddyInviteAck( Memento * i_pMemento, PACKET * i_pPacket )
{
	namespace				B = ::Packet::Service::Buddy;
	namespace				E = ::GameServer::Buddy::E_QUERY;

	B::CQ_InviteAck * pReq	= static_cast< B::CQ_InviteAck * >( i_pPacket );
	char					szName[ B::s_nNameLen ];

	B::CopyName( i_pPacket, szName, sizeof( szName ) );
	if( szName[ 0 ] == '\0' )
	{
		return;
	}

	try
	{
		IQUERY * pQuery		= IQUERY::IFACTORY()->Create( E::REQ_ACCEPT );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "SP_GS_BUDDY_ACCEPT" ) );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@i_user_no" ), STRING( i_pMemento->GetUserNo().GetCSTR() ), TRUE, 20 );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@i_nick" ), STRING( szName ), TRUE, 40 );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@i_accept" ), (int)pReq->m_byAccept, TRUE );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_target_user_no" ), STRING( "" ), FALSE, 20 );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_target_nick" ), STRING( "" ), FALSE, 40 );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_accept" ), 0, FALSE );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_sp_rtn" ), 0, FALSE );

		IQUERY::IREQUESTER()->Regist( pQuery, i_pMemento->GetPlayer() );
	}
	catch( ... )
	{
	}
}

//
// 566. The client already dropped the row from its own list before sending
// this, so an answer is what puts the two ends back in agreement.
//
void
Lobby::onBuddyRemove( Memento * i_pMemento, PACKET * i_pPacket )
{
	namespace				B = ::Packet::Service::Buddy;
	namespace				E = ::GameServer::Buddy::E_QUERY;

	char					szName[ B::s_nNameLen ];

	B::CopyName( i_pPacket, szName, sizeof( szName ) );
	if( szName[ 0 ] == '\0' )
	{
		return;
	}

	try
	{
		IQUERY * pQuery		= IQUERY::IFACTORY()->Create( E::REQ_DEL );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "SP_GS_BUDDY_DEL" ) );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@i_user_no" ), STRING( i_pMemento->GetUserNo().GetCSTR() ), TRUE, 20 );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@i_nick" ), STRING( szName ), TRUE, 40 );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_target_user_no" ), STRING( "" ), FALSE, 20 );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_target_nick" ), STRING( "" ), FALSE, 40 );
		IQUERY::IBUILDER()->Build( pQuery, STRING( "@o_sp_rtn" ), 0, FALSE );

		IQUERY::IREQUESTER()->Regist( pQuery, i_pMemento->GetPlayer() );
	}
	catch( ... )
	{
	}
}

//
// The answers. i_strBuddyNo is the player the database resolved from the
// nickname, so a notification can reach him even though the client only knows
// names.
//
void
Lobby::onBuddyResponse( Memento * i_pMemento, int i_nCode, int i_nRtn, const char * i_pRows, const char * i_strBuddyNo, const char * i_strBuddyNick, int i_nAccept )
{
	namespace				E = ::GameServer::Buddy::E_QUERY;

	STRING					strMine( i_pMemento->GetStock().GetNick() );
	const char *			pNick	= ( i_strBuddyNick != NULL ) ? i_strBuddyNick : "";
	const char *			pMine	= strMine.GetCSTR();
	IPlayer *				pTarget;

	switch( i_nCode )
	{
	case E::REQ_LIST :
		{
			if( i_nRtn != 0 || i_pRows == NULL )
			{
				break;
			}
			this->sendBuddyList( i_pMemento, i_pRows );
		}
		break;

	case E::REQ_WATCH :
		{
			if( i_nRtn != 0 || i_pRows == NULL )
			{
				break;
			}
			this->notifyBuddyPresence( i_pMemento, i_pRows, 1 );
			::GameServer::Buddy::SetWatchers( i_pMemento->GetUserNo().GetCSTR(), i_pRows );
		}
		break;

	case E::REQ_ADD :
		{
			//
			// every code the database can return has a sentence in the
			// client's own GameText.xml, so the player always reads why.
			//
			switch( i_nRtn )
			{
			case 0 :
				this->sendBuddyResult( i_pMemento->GetPlayer(), 0, pNick );

				pTarget		= this->findBuddyPlayer( i_strBuddyNo );
				if( pTarget != NULL )
				{
					this->sendBuddyInvite( pTarget, pMine );
				}
				break;

			case -1 :	// "Error: User not found."
				this->sendBuddyResult( i_pMemento->GetPlayer(), 1, pNick );
				break;

			case -2 :	// "You are already Buddy with this user."
				this->sendBuddyResult( i_pMemento->GetPlayer(), 2, pNick );
				break;

			case -3 :	// "Please wait a few seconds before sending another invite."
				this->sendBuddyResult( i_pMemento->GetPlayer(), 7, pNick );
				break;

			case -4 :	// "You cannot add yourself as a Buddy."
				this->sendBuddyResult( i_pMemento->GetPlayer(), 3, pNick );
				break;

			case -5 :	// "You can't have more than 50 buddies."
				this->sendBuddyResult( i_pMemento->GetPlayer(), 4, pNick );
				break;

			default :	// "Error: Failed to send Buddy request."
				this->sendBuddyResult( i_pMemento->GetPlayer(), 8, pNick );
				break;
			}
		}
		break;

	case E::REQ_ACCEPT :
		{
			if( i_nRtn == -99 )
			{
				this->sendBuddyResult( i_pMemento->GetPlayer(), 8, pNick );
				break;
			}
			if( i_nRtn != 0 )
			{
				break;
			}

			pTarget			= this->findBuddyPlayer( i_strBuddyNo );

			if( i_nAccept == 1 )
			{
				this->sendBuddyStatus( i_pMemento->GetPlayer(), pNick, 0, 0, this->isBuddyOnline( i_strBuddyNo ) ? 1 : 0 );
				if( pTarget != NULL )
				{
					this->sendBuddyStatus( pTarget, pMine, 0, 0, 1 );
				}
			}
			else if( pTarget != NULL )
			{
				//
				// -1 in the result field is what makes the client print
				// "doesn't want to be your Buddy" (CShell.dll 0x1015dcdf).
				//
				this->sendBuddyStatus( pTarget, pMine, -1, 0, 0 );
			}
		}
		break;

	case E::REQ_DEL :
		{
			if( i_nRtn == 0 )
			{
				this->sendBuddyRemoveResult( i_pMemento->GetPlayer(), 0, pNick );

				pTarget		= this->findBuddyPlayer( i_strBuddyNo );
				if( pTarget != NULL )
				{
					this->sendBuddyRemoveResult( pTarget, 0, pMine );
				}
			}
			else if( i_nRtn == -1 )
			{
				this->sendBuddyRemoveResult( i_pMemento->GetPlayer(), 1, pNick );
			}
			else if( i_nRtn == -2 )
			{
				this->sendBuddyRemoveResult( i_pMemento->GetPlayer(), 2, pNick );
			}
		}
		break;

	default :
		break;
	}
}

} /* Login */
} /* State */				} /* Player */				} /* GameServer */
