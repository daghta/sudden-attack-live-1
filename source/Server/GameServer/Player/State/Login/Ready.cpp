#include "StdAfx.h"

#include "./Ready.h"
#include "./Lobby.h"
#include "../Fin.h"

#include "../../Memento.h"
#include "../../../IChannel.h"
#include "../../../IServer.h"
#include "../../../IRoom.h"
#include "../../../ICaster.h"
#include "../../../IPlayer.h"
#include "../../../../Share/Packet/Builder.h"
#include "../../../../Share/Packet/Service/Channel.h"
#include "../../../../Share/Packet/Service/Room.h"
#include "../../../../Share/Packet/Service/Player.h"
#include "../../../../Dispatcher/IConsole.h"
#include "../../../../Dispatcher/ITime.h"
#include "../../../../Share/Packet/Service/Achievement.h"
#include "../../Achievement/Cast.h"
#include "../StateDebug.h"

namespace GameServer {		namespace Player {			namespace State {
namespace Login {

Ready::Ready()
{
	this->install();
}

Ready::~Ready()
{
	this->uninstall();
}

CBOOL
Ready::OnPacket( Memento * i_pMemento, PACKET * i_pPacket )
{
	namespace				C = ::Packet::Service::Channel;

	switch( i_pPacket->GetCommand() )
	{
	case C::CQ_Join::s_nCode :
		this->onJoin( i_pMemento, i_pPacket );
		break;

	case C::CN_Refresh::s_nCode :
		this->onRefresh( i_pMemento, i_pPacket );
		break;

	// 573: the channel-list screen opened (sender 0x1014fbc0). The deployed
	// client has no receive handler for it, so the answer is the channel list
	// itself: 200 then one 201 per channel, in that order, because 201 is
	// dropped unless 200 has already put the client into state 6.
	case C::CQ_EnterChannel::s_nCode :
		this->onEnterChannel( i_pMemento, i_pPacket );
		break;

	case C::CQ_ExitChannel::s_nCode :
		break;

	default:
		// The clan page's commands belong to the lobby's clan handling, and a
		// client can be on the room list, where the Clan button is, before it
		// has joined a channel.
		LOBBY()->OnClanPacket( i_pMemento, i_pPacket );
		// The record screen's requests are answered from the same place for
		// the same reason: the screen they came from is not this state.
		LOBBY()->OnAchievementPacket( i_pMemento, i_pPacket );
		// The shop button is on this screen too (700 arrives from the room
		// list), so the shop is answered from here as well.
		LOBBY()->OnItemPacket( i_pMemento, i_pPacket );
		break;
	}

	return TRUE;
}

void
Ready::OnClose( Memento * i_pMemento )
{
	i_pMemento->GetPlayer()->LogoutProcess();
	i_pMemento->SetState( FIN() );
}

void
Ready::OnResponse( Memento * i_pMemento, IQUERY * i_pQuery )
{
	// A query can finish after the player has moved on to READY: the game-result
	// read (REQ_READ) is issued from LOGINED and its answer comes back asynchronously.
	// This used to be a bare DEBUG_BREAK, so that late answer killed the server -
	// exit code -2147483645 (0x80000003, STATUS_BREAKPOINT) about a second after
	// READY, which closed the client's socket and made it show "The connection to
	// the main server has been lost" (run 52932880678). Log it and keep the session.
	LogQueryInWrongState( "Ready" );
}

inline void
Ready::onJoin( Memento * i_pMemento, PACKET * i_pPacket )
{
	namespace				C = ::Packet::Service::Channel;

	Assert( i_pPacket->GetCommand() == C::CQ_Join::s_nCode );

	C::CQ_Join * pReq		= static_cast<C::CQ_Join *>( i_pPacket );

	IChannel * pChannel		= ISERVER()->Search( pReq->m_byChannelIndex );
	CBYTE byResult			= this->joinable( pChannel );
	if( byResult != C::SA_Join::E_RESULT::SUCCESS )
	{
		this->castJoinFail( i_pMemento, byResult );
		return;
	}
	// The player is in the lobby before the acknowledgement is cast, not after
	// it. 203 carries a user count that has to equal the 502 entries that
	// follow it, and the joining player is one of the users in that lobby: they
	// belong in the list, and a lobby where you cannot see yourself is wrong
	// whatever the packets do. Adding them afterwards made a lone join report
	// zero users and send no entry at all, which is a lobby the client has
	// nothing to fill.
	//
	// AddPlayer casts the enter notices, so the joiner receives one 600 per
	// room in the channel before the 203. That is harmless: a 600 that arrives
	// before the acknowledgement only decrements a counter the 203 is about to
	// overwrite, and castRoomList sends the room list again right after it.
	pChannel->GetLobby()->AddPlayer( i_pMemento->GetPlayer() );
	i_pMemento->SetRoom( pChannel->GetLobby() );
	i_pMemento->SetChannel( pChannel );
	i_pMemento->SetState( LOBBY() );

	this->castJoinSuccess( i_pMemento, pChannel );
}

inline void
Ready::onRefresh( Memento * i_pMemento, PACKET * i_pPacket )
{
	namespace				C = ::Packet::Service::Channel;

	Assert( i_pPacket->GetCommand() == C::CN_Refresh::s_nCode );

	this->castChannelList( i_pMemento );
}

inline void
Ready::onEnterChannel( Memento * i_pMemento, PACKET * i_pPacket )
{
	namespace				C = ::Packet::Service::Channel;

	Assert( i_pPacket->GetCommand() == C::CQ_EnterChannel::s_nCode );

	this->castChannelList( i_pMemento );

	// Test hook, off unless Config.ini sets it: AutoJoinChannel puts the
	// player into that channel as if 202 had arrived, so a run with no input
	// automation can still walk the room state machine. It reuses the real
	// onJoin, so nothing here is a second implementation of joining.
	INT nAuto			= -1;
	try
	{
		nAuto			= atoi( ::Dispatcher::ICONSOLE()->Read( STRING( "AutoJoinChannel" ) ).GetCSTR() );
	}
	catch( ... )
	{
		nAuto			= -1;
	}
	if( nAuto < 0 )
	{
		return;
	}

	C::CQ_Join * pReq	= ::Packet::Builder::Build<C::CQ_Join>();
	pReq->m_byChannelIndex	= static_cast<unsigned char>( nAuto );
	this->onJoin( i_pMemento, pReq );

	// Second test hook, same reason: AutoRoom makes the room the player would
	// have created with 610 and hands it the host mandate and the match
	// address, which is what the start path sends once a room starts. It goes
	// through Lobby::onCreateRoom, so the room is a real room.
	INT nRoom				= 0;
	try
	{
		nRoom				= atoi( ::Dispatcher::ICONSOLE()->Read( STRING( "AutoRoom" ) ).GetCSTR() );
	}
	catch( ... )
	{
		nRoom				= 0;
	}
	if( nRoom != 0 )
	{
		LOBBY()->TestCreateRoom( i_pMemento );
		LOBBY()->TestStartMatch( i_pMemento );
	}
}

inline void
Ready::castChannelList( Memento * i_pMemento )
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

		// The deployed client reads a NUL-terminated name at +0xa; the 2009
		// struct had none. This is the string the channel row shows.
		STRING strName;
		strName.Printf( "Channel %d", pChannel->GetIndex() + 1 );
		pNoti->SetName( strName.GetCSTR() );

		ICASTER()->Cast( i_pMemento->GetPlayer(), pNoti );
		
		pChannel				= ISERVER()->GetNextChannel();
	}
}

inline void
Ready::castRoomList( Memento * i_pMemento, IChannel * i_pChannel )
{
	namespace				R = ::Packet::Service::Room;

	IRoom * pRoom			= i_pChannel->GetFirstRoom();
	while( pRoom != NULL )
	{
		R::SN_Enter * pNoti		= ::Packet::Builder::Build<R::SN_Enter>();
		pNoti->m_nRoomIndex		= pRoom->GetIndex();
		pNoti->m_byUsers		= pRoom->GetPlayerCount();
		pNoti->m_stOption		= pRoom->GetOption();
		pNoti->m_byNetLoss		= 0;	// the host's net loss; 0 is an honest "no data yet"

		IPlayer * pCaptain		= pRoom->GetCaptain();
		if( pCaptain != NULL )
		{
			pNoti->Set( pCaptain->GetMemento()->GetStock().GetNick(), pRoom->GetName().GetCSTR() );
		}
		else
		{
			pNoti->Set( "", pRoom->GetName().GetCSTR() );
		}
		ICASTER()->Cast( i_pMemento->GetPlayer(), pNoti );

		pRoom					= i_pChannel->GetNextRoom();
	}
}

inline void
Ready::castJoinFail( Memento * i_pMemento, CBYTE i_byResult )
{
	typedef					::Packet::Service::Channel::SA_Join
							SA_JOIN;
	SA_JOIN * pAck			= ::Packet::Builder::Build<SA_JOIN>();
	pAck->m_byResult		= i_byResult;

	ICASTER()->Cast( i_pMemento->GetPlayer(), pAck );
}

inline void
Ready::castJoinSuccess( Memento * i_pMemento, IChannel * i_pChannel )
{
#ifdef _DEVDEBUG
RETURN:
	IRoom * pRoom			= i_pChannel->GetFirstRoom();
	while( pRoom != NULL )
	{
		if( pRoom->GetPlayerCount() == 0 )
		{
			i_pChannel->RemoveRoom( pRoom );
			goto RETURN;
		}
		pRoom				= i_pChannel->GetNextRoom();
	}
#endif
	typedef					::Packet::Service::Channel::SA_Join
							SA_JOIN;
	SA_JOIN * pAck			= ::Packet::Builder::Build<SA_JOIN>();
	pAck->m_byResult		= static_cast<BYTE>( SA_JOIN::E_RESULT::SUCCESS );
	pAck->m_nRoomCount		= i_pChannel->GetRoomCount();

	// 203 is a promise, not a summary. The client stores this room count at
	// [client+0x1298] and the user count at [client+0x1294], decrements the
	// first once per 600 (0x101573e1) and the second once per 502
	// (0x10157510, the case body that starts at 0x101574d1), and only opens
	// the list when both are zero (0x101521e0). So the two numbers here must
	// equal the packets that follow, exactly: one short and the list never
	// opens, one extra and the counter goes negative.
	//
	// The user entry is 502, not 601: the dispatch table resolves 502 to the
	// block at 0x101574d1, and that block is the one that decrements the user
	// counter. 601 (handler 0x10157400) is something else and is not part of
	// the list.
	//
	// The joiner is in the lobby by the time this runs (onJoin adds the player
	// before casting), but the receiving player is counted OUT of this burst.
	// The client already holds its own row from SN_MyProperty (200) at login,
	// and a self entry here makes it draw that row twice: run 53300050225, one
	// client, one 502 on the wire, two identical Pilot1041 rows in the Lobby
	// Player List, while the same player showed once in the room's team list.
	// CastEnter already sends a player the rows of the others only, so this
	// matches it. The count and the 502 loop below must still agree exactly:
	// the client decrements the 203 user count once per 502 and opens the list
	// only when it reaches zero.
	INT nUsers				= 0;
	IPlayer * pUser			= i_pChannel->GetLobby()->GetFirstPlayer();
	while( pUser != NULL )
	{
		if( pUser != i_pMemento->GetPlayer() )
		{
			nUsers ++;
		}
		pUser				= i_pChannel->GetLobby()->GetNextPlayer();
	}

	// Probe, off unless Config.ini sets ProbeUserFields. It adds one user entry
	// whose unnamed fields carry sentinels, so a single run's screenshot says
	// which field is drawn where. It is counted here like any other user, so
	// the client's counter still reaches zero.
	INT nProbe				= 0;
	try
	{
		nProbe				= atoi( ::Dispatcher::ICONSOLE()->Read( STRING( "ProbeUserFields" ) ).GetCSTR() );
	}
	catch( ... )
	{
		nProbe				= 0;
	}
	if( nProbe != 0 )
	{
		nUsers ++;
	}

	pAck->m_nUserCount		= static_cast<short>( nUsers );

	ICASTER()->Cast( i_pMemento->GetPlayer(), pAck );

	this->castRoomList( i_pMemento, i_pChannel );

	// One 502 per other user, in the same order the count was taken.
	namespace				P = ::Packet::Service::Player;
	pUser					= i_pChannel->GetLobby()->GetFirstPlayer();
	while( pUser != NULL )
	{
		if( pUser == i_pMemento->GetPlayer() )
		{
			pUser				= i_pChannel->GetLobby()->GetNextPlayer();
			continue;
		}

		P::SN_EnterLobby * pNoti	= ::Packet::Builder::Build<P::SN_EnterLobby>();
		pNoti->m_nIndex			= pUser->GetIndex();
		pNoti->m_byGrade		= pUser->GetMemento()->GetStock().m_byGrade;
		pNoti->m_byTeam			= static_cast<unsigned char>( pUser->GetMemento()->GetTeam() );
		pNoti->m_byState		= static_cast<unsigned char>( pUser->GetState() );
		pNoti->m_bCaptain		= ( pUser == i_pChannel->GetLobby()->GetCaptain() );
		pNoti->SetNick( pUser->GetMemento()->GetStock().GetNick() );
		ICASTER()->Cast( i_pMemento->GetPlayer(), pNoti );

		// What each row carried, so a run says from the server side whether a
		// repeated name in the list is the packet or the client's drawing.
		STRING strRow;
		strRow.Printf( "Dev\t%s\t502\tU(%d)\tindex=%d nick=%s\r\n",
						::Dispatcher::ITIME()->GetTime().GetCSTR(),
						i_pMemento->GetPlayer()->GetIndex(),
						pNoti->m_nIndex,
						pUser->GetMemento()->GetStock().GetNick() );
		::Dispatcher::ICONSOLE()->Write( strRow );

		pUser					= i_pChannel->GetLobby()->GetNextPlayer();
	}

	if( nProbe != 0 )
	{
		// Sentinels a row can show and a screenshot can be read against: 11, 22,
		// 33, 44, 55, 66, 77 in the seven dwords, 6 in the byte at +8, 7 in the
		// byte at +0x28, and a marker string where the 11-byte string goes.
		P::SN_EnterLobby * pProbe	= ::Packet::Builder::Build<P::SN_EnterLobby>();
		pProbe->m_nIndex		= 0x50524f42;	// "PROB"
		pProbe->m_byGrade		= 6;
		pProbe->m_byTeam		= 0;
		pProbe->m_byState		= 0;
		pProbe->m_bCaptain		= FALSE;
		pProbe->m_nExtra0c		= 11;
		pProbe->m_nExtra10		= 22;
		pProbe->m_nExtra14		= 33;
		pProbe->m_nExtra18		= 44;
		pProbe->m_nExtra1c		= 55;
		pProbe->m_nExtra20		= 66;
		pProbe->m_nExtra24		= 77;
		pProbe->m_byExtra28		= 7;
		pProbe->SetNick( "PROBE" );
		const char * pstrMark	= "MARK";
		for( int m = 0; m < 11; m++ )
		{
			pProbe->m_strMark52[ m ] = ( m < 4 ) ? pstrMark[ m ] : '\0';
		}
		ICASTER()->Cast( i_pMemento->GetPlayer(), pProbe );
	}
}

inline CBYTE
Ready::joinable( IChannel * i_pChannel )
{
	typedef					::Packet::Service::Channel::SA_Join::E_RESULT
							E_RESULT;

	if( i_pChannel == NULL )
	{
		return E_RESULT::WRONG_INDEX;
	}

	if( i_pChannel->GetMaxUser() == i_pChannel->GetCurrentUser() )
	{
		return E_RESULT::FULL;
	}

	return E_RESULT::SUCCESS;
}

} /* Login */
} /* State */				} /* Player */				} /* GameServer */