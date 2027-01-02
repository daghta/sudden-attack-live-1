#include "StdAfx.h"

#include "./BuffRoom.h"
#include "./PlayReady.h"
#include "./Inventory.h"
#include "../Login/Lobby.h"
#include "../Play/RespawnRoom.h"
#include "../Play/BombRoom.h"
#include "../Fin.h"

#include "../CommonProcess/OnWhisper.h"
#include "../CommonProcess/OnFind.h"
#include "./BuffRoomProcess/OnChangeOption.h"
#include "./BuffRoomProcess/OnChangeTeam.h"
#include "./BuffRoomProcess/OnReady.h"
#include "./BuffRoomProcess/OnStart.h"
#include "./BuffRoomProcess/OnChat.h"

#include "../../../IChannel.h"
#include "../../../IRoom.h"
#include "../../../Room/IProcess.h"
#include "../../../Player/IResult.h"
#include "../../../ICaster.h"
#include "../../../../Dispatcher/IConsole.h"

#include "../../../../Share/Packet/Builder.h"
#include "../../../../Share/Packet/Service/Play.h"
#include "../../../../Share/Packet/Service/Player.h"
#include "../../../../Share/Packet/Service/Room.h"
#include "../../../../Share/Packet/Service/Game.h"
#include "../StateDebug.h"

namespace GameServer {		namespace Player {			namespace State {
namespace Buff {

BuffRoom::BuffRoom()
{
	this->install();
}

BuffRoom::~BuffRoom()
{
	this->uninstall();
}

CBOOL
BuffRoom::OnPacket( Memento * i_pMemento, PACKET * i_pPacket )
{
	namespace				P = ::Packet::Service::Play;
	namespace				R = ::Packet::Service::Room;
	namespace				U = ::Packet::Service::Player;
	namespace				G = ::Packet::Service::Game;

	switch( i_pPacket->GetCommand() )
	{
	case R::NN_ChangeOption::s_nCode :
		BuffRoomProcess::OnChangeOption::Execute( i_pMemento, i_pPacket );
		break;

	case R::CQ_Away::s_nCode :
		this->onAway( i_pMemento, i_pPacket );
		break;

	case R::NN_ChangeTitle::s_nCode :
		this->onChangeTitle( i_pMemento, i_pPacket );
		break;

	case R::CQ_ChangeCaptain::s_nCode :
		this->onChangeCaptain( i_pMemento, i_pPacket );
		break;

	case R::NN_Chat::s_nCode :
		BuffRoomProcess::OnChat::Execute( i_pMemento, i_pPacket );
		break;

	case P::NN_Ready::s_nCode :	//非caption准备
		BuffRoomProcess::OnReady::Execute( i_pMemento, i_pPacket );
		break;

	case P::NN_Inventory::s_nCode :
		this->onInventory( i_pMemento, i_pPacket );
		break;

	case P::CN_Start::s_nCode ://caption准备
		BuffRoomProcess::OnStart::Execute( i_pMemento, i_pPacket );
		break;

	case P::SS_Start::s_nCode ://caption准备中触发的signal
		this->onStart( i_pMemento );
		break;

	case U::NN_ChangeTeam::s_nCode :
		BuffRoomProcess::OnChangeTeam::Execute( i_pMemento, i_pPacket );
		break;

	case U::NN_Whisper::s_nCode :
		CommonProcess::OnWhisper::Execute( i_pMemento, i_pPacket );
		break;

	case U::CQ_Find::s_nCode :
		CommonProcess::OnFind::Execute( i_pMemento, i_pPacket );
		break;

	case U::CN_Out::s_nCode :
		this->onOut( i_pMemento, i_pPacket );
		break;

	case U::SS_Out::s_nCode :
		this->onOut( i_pMemento );
		break;

	case U::CN_Info::s_nCode :
		this->onInfo( i_pMemento, i_pPacket );
		break;

	case U::SS_ChangeTeam::s_nCode :
		this->onChangeTeam( i_pMemento );
		break;

	case G::SS_Play::s_nCode :
		this->onPlay( i_pMemento );
		break;

	case G::SS_End::s_nCode :
		this->onEnd( i_pMemento );
		break;
	case P::CQ_ViewLobby::s_nCode:	//服务器没有，查询lobby中的角色信息
		OnViewLobby(i_pMemento );
		break;

	default:
		// The clan page can be open while the player is in a room: the
		// client has a separate exit for it from screen 10 (571), which is
		// the room screen, so the clan commands are handed to the lobby's
		// clan handling from here as well.
		::GameServer::Player::State::Login::LOBBY()->OnClanPacket( i_pMemento, i_pPacket );
		// The record screen's requests (653, 655, 657, 659) come from the same
		// screen transitions, and the room screen is where the player is when
		// they open it from a room, so they are answered from here too.
		::GameServer::Player::State::Login::LOBBY()->OnAchievementPacket( i_pMemento, i_pPacket );
		// The shop can be opened from inside a room as well; the client's 700
		// says whether it came from training, not which screen it was on.
		::GameServer::Player::State::Login::LOBBY()->OnItemPacket( i_pMemento, i_pPacket );
		return TRUE;
	}

	return TRUE;
}

void
BuffRoom::OnClose( Memento * i_pMemento )
{
	namespace				R = ::Packet::Service::Room;
	namespace				P = ::Packet::Service::Player;

	IRoom * pOldRoom		= i_pMemento->GetRoom();
	IRoom * pLobby			= i_pMemento->GetChannel()->GetLobby();

	pOldRoom->RemovePlayer( i_pMemento->GetPlayer() );
	i_pMemento->SetRoom( NULL );

	if( pOldRoom->GetPlayerCount() == 0 )
	{
		pOldRoom->GetChannel()->RemoveRoom( pOldRoom );
		IRoom::IFACTORY()->Destroy( pOldRoom );
	}

	i_pMemento->GetPlayer()->LogoutProcess();
	i_pMemento->SetState( FIN() );
}

void
BuffRoom::OnResponse( Memento * i_pMemento, IQUERY * i_pQuery )
{
	LogQueryInWrongState( "BuffRoom" );
}

inline void
BuffRoom::onInventory( Memento * i_pMemento, PACKET * i_pPacket )
{
	typedef					::Packet::Service::Play::NN_Inventory
							NN_INVENTORY;
	Assert( i_pPacket->GetCommand() == NN_INVENTORY::s_nCode );

	NN_INVENTORY * pRelay	= static_cast<NN_INVENTORY *>( i_pPacket );

	if( pRelay->m_bInventory == false )
	{
		return;
	}

	if( pRelay->m_nIndex != i_pMemento->GetPlayer()->GetIndex() )
	{
		return;
	}

	if( i_pMemento->IsReady() == TRUE )
	{
		i_pMemento->SetReady( FALSE );
//		return;
	}

	IPlayer * pPlayer		= i_pMemento->GetRoom()->GetFirstPlayer();
	while( pPlayer != NULL )
	{
		if( pPlayer->GetState() == IPlayer::E_STATE::BUFF ||
			pPlayer->GetState() == IPlayer::E_STATE::READY )
		{
			ICASTER()->Cast( pPlayer, pRelay );
		}
		pPlayer				= i_pMemento->GetRoom()->GetNextPlayer();
	}
	i_pMemento->SetState( INVENTORY() );
	
}

inline void
BuffRoom::onAway( Memento * i_pMemento, PACKET * i_pPacket )
{
#ifdef _DEVDEBUG
RETURN:
	IRoom * pRoom			= i_pMemento->GetChannel()->GetFirstRoom();
	while( pRoom != NULL )
	{
		if( pRoom->GetPlayerCount() == 0 )
		{
			i_pMemento->GetChannel()->RemoveRoom( pRoom );
			goto RETURN;
		}
		pRoom				= i_pMemento->GetChannel()->GetNextRoom();
	}
#endif

	namespace				R = ::Packet::Service::Room;
	namespace				P = ::Packet::Service::Player;
	R::SA_Away * pAck		= ::Packet::Builder::Build<R::SA_Away>();

	IRoom * pOldRoom		= i_pMemento->GetRoom();
	IRoom * pLobby			= i_pMemento->GetChannel()->GetLobby();
	pAck->m_nRoomCount		= i_pMemento->GetChannel()->GetRoomCount();
	pAck->m_nUserCount		= pLobby->GetPlayerCount();
	ICASTER()->Cast( i_pMemento->GetPlayer(), pAck );

	pLobby->AddPlayer( i_pMemento->GetPlayer() );
	pOldRoom->RemovePlayer( i_pMemento->GetPlayer() );
	i_pMemento->SetReady( FALSE );
	i_pMemento->SetRoom( pLobby );

	if( pOldRoom->GetPlayerCount() == 0 )
	{
		pOldRoom->GetChannel()->RemoveRoom( pOldRoom );
		IRoom::IFACTORY()->Destroy( pOldRoom );
	}

	i_pMemento->SetState( Login::LOBBY() );
}

inline void
BuffRoom::onStart( Memento * i_pMemento )
{
	typedef					::Packet::Service::Play::SN_PlayReady
							SN_PLAYREADY;

	if( i_pMemento->IsReady() == FALSE )
	{
		typedef				::Packet::Service::Room::SN_Play
							SN_PLAY;
		SN_PLAY * pNoti		= ::Packet::Builder::Build<SN_PLAY>();
		pNoti->m_nRoomIndex	= i_pMemento->GetRoom()->GetIndex();
		ICASTER()->Cast( i_pMemento->GetPlayer(), pNoti );
		return;
	}

	i_pMemento->GetPlayer()->InitPlay();

	SN_PLAYREADY * pNoti	= ::Packet::Builder::Build<SN_PLAYREADY>();

	ICASTER()->Cast( i_pMemento->GetPlayer(), pNoti );

	if( i_pMemento->GetPlayer() == i_pMemento->GetRoom()->GetTempSuperPeer() )
	{
		typedef				::Packet::Service::Play::SN_Host
							SN_HOST;
		// This is the 408 the client actually receives: Event.txt shows it
		// straight after State BUFFROOM, and until now it carried an empty
		// address and a zero port. The client's handler reads a port word at
		// +4 and a NUL-terminated address at +8 and hands both to the host
		// start; given zeroes the start fails and the client answers 409 with
		// result 1 and its own port, then sits on the loading screen.
		SN_HOST * pNoti		= ::Packet::Builder::Build<SN_HOST>();
		WORD wPort			= 0;
		try
		{
			INT nPort		= atoi( ::Dispatcher::ICONSOLE()->Read( STRING( "MatchPort" ) ).GetCSTR() );
			if( nPort <= 0 )
			{
				nPort		= atoi( ::Dispatcher::ICONSOLE()->Read( STRING( "Port" ) ).GetCSTR() ) + 1;
			}
			if( nPort <= 1 )
			{
				nPort		= 12001;
			}
			wPort			= static_cast<WORD>( nPort );
		}
		catch( ... )
		{
			wPort			= 12001;
		}
		STRING strHostIP( "127.0.0.1" );
		pNoti->m_nPort		= wPort;
		pNoti->SetIP( strHostIP.GetCSTR() );
		STRING strSent;
		strSent.Printf( "Dev\t408 host mandate to U(%d): address %s port %d\r\n",
						(int)i_pMemento->GetPlayer()->GetIndex(),
						strHostIP.GetCSTR(),
						(int)wPort );
		::Dispatcher::ICONSOLE()->Write( strSent );
		ICASTER()->Cast( i_pMemento->GetPlayer(), pNoti );
	}

	i_pMemento->SetState( PLAYREADY() );

	i_pMemento->SetIntrusion( FALSE );

	Room::IPROCESS()->CastStateForPlay( i_pMemento->GetPlayer(), i_pMemento->GetRoom() );

}

inline void
BuffRoom::onEnd( Memento * i_pMemento )
{
	typedef					::Packet::Service::Room::SN_Buff
							SN_BUFF;
	SN_BUFF * pNoti			= ::Packet::Builder::Build<SN_BUFF>();
	pNoti->m_nRoomIndex		= i_pMemento->GetRoom()->GetIndex();
	ICASTER()->Cast( i_pMemento->GetPlayer(), pNoti );
}

inline void
BuffRoom::onPlay( Memento * i_pMemento )
{
	typedef					::LogicObject::Room::Option::E_MODE
							E_MODE;

	i_pMemento->GetPlayer()->InitPlay();

	switch( i_pMemento->GetRoom()->GetOption().GetMode() )
	{
	case E_MODE::RESPAWN :
		i_pMemento->SetState( Play::RESPAWNROOM() );
		break;
	
	case E_MODE::BOMB :
		i_pMemento->SetState( Play::BOMBROOM() );
		break;
	
	default:
		{
			// Only RESPAWN and BOMB have a play state. For anything else say which
			// mode arrived and stay where we are: DEBUG_BREAK is an INT 3 here and
			// would take the whole server down instead of leaving the player put.
			STRING strLog;
			strLog.Printf( "BuffRoom : onPlay : no play state for mode %u\r\n",
							static_cast<unsigned int>( i_pMemento->GetRoom()->GetOption().GetMode() ) );
			::Dispatcher::ICONSOLE()->Output( strLog );
		}
		break;
	}

}

inline void
BuffRoom::onOut( Memento * i_pMemento, PACKET * i_pPacket )
{
	namespace				P = ::Packet::Service::Player;
	Assert( i_pPacket->GetCommand() == P::CN_Out::s_nCode );

	if( i_pMemento->GetPlayer() != i_pMemento->GetRoom()->GetCaptain() )
	{
		return;
	}

	P::CN_Out * pReq		= static_cast<P::CN_Out *>( i_pPacket );
	IPlayer * pPlayer		=i_pMemento->GetRoom()->FindPlayer( pReq->m_nIndex );
	if( pPlayer == NULL )
	{
		return;
	}

	ICASTER()->Signal( pPlayer, P::SS_Out::s_nCode );
}

inline void
BuffRoom::onOut( Memento * i_pMemento )
{
	namespace				P = ::Packet::Service::Player;
	P::SN_Out * pAck		= ::Packet::Builder::Build<P::SN_Out>();

	IRoom * pOldRoom		= i_pMemento->GetRoom();
	IRoom * pLobby			= i_pMemento->GetChannel()->GetLobby();
	pAck->m_nRoomCount		= i_pMemento->GetChannel()->GetRoomCount();
	pAck->m_nUserCount		= pLobby->GetPlayerCount();
	ICASTER()->Cast( i_pMemento->GetPlayer(), pAck );

	pLobby->AddPlayer( i_pMemento->GetPlayer() );
	pOldRoom->RemovePlayer( i_pMemento->GetPlayer() );
	i_pMemento->SetReady( FALSE );
	i_pMemento->SetRoom( pLobby );

	if( pOldRoom->GetPlayerCount() == 0 )
	{
		pOldRoom->GetChannel()->RemoveRoom( pOldRoom );
		IRoom::IFACTORY()->Destroy( pOldRoom );
	}

	i_pMemento->SetState( Login::LOBBY() );
}

inline void
BuffRoom::onInfo( Memento * i_pMemento, PACKET * i_pPacket )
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
	//
	// Zero the payload before filling it. 517 is 0x130 bytes and we set five
	// fields in it: everything else - the sub-struct at 0x20, the reserved
	// runs, the block at 0x112 - would otherwise carry whatever
	// the builder's buffer last held, and the popup prints what it reads. The
	// first 4 bytes are the length and command the builder has just written,
	// so the zeroing starts after them.
	//
	memset( reinterpret_cast< char * >( pAck ) + sizeof( CPacket ), 0, sizeof( * pAck ) - sizeof( CPacket ) );
	pAck->m_nIndex			= pPlayer->GetIndex();
	//
	// 517 carries a name and a record block. The character and result blocks the
	// old 88-byte packet had are not in this layout. The client looks the name up
	// in its own player records, so a packet without it prints a number where the
	// name belongs - that was the garbage in the identity line.
	//
	// The record line reads five counts: kills and deaths on the '%u / %u' pair
	// line at 0x50 and 0x54, wins, losses and draws at 0x60, 0x64 and 0x68. The
	// client adds the three and divides for both percentages itself, so only the
	// counts are sent.
	pAck->SetName( pPlayer->GetMemento()->GetStock().GetNick() );
	pAck->m_nKill			= pPlayer->GetResult()->GetTotalResult()->m_nKill;
	pAck->m_nDeath			= pPlayer->GetResult()->GetTotalResult()->m_nDeath;
	pAck->m_nWin			= pPlayer->GetResult()->GetTotalResult()->m_nWin;
	pAck->m_nLose			= pPlayer->GetResult()->GetTotalResult()->m_nLose;
	pAck->m_nDraw			= pPlayer->GetResult()->GetTotalResult()->m_nDraw;

	ICASTER()->Cast( i_pMemento->GetPlayer(), pAck );

	//
	// 556 is the packet the popup actually reads; 517 above sets up a different
	// panel and hides this one when it is up. Sent after the 517 cast on purpose:
	// the fill has to come after the hide. See SN_PlayerPopup in
	// Share/Packet/Service/Player.h for the proof.
	//
	P::SN_PlayerPopup * pPopup	= ::Packet::Builder::Build<P::SN_PlayerPopup>();
	memset( reinterpret_cast< char * >( pPopup ) + sizeof( CPacket ), 0, sizeof( * pPopup ) - sizeof( CPacket ) );
	pPopup->SetName( pPlayer->GetMemento()->GetStock().GetNick() );
	pPopup->m_nKill			= pPlayer->GetResult()->GetTotalResult()->m_nKill;
	pPopup->m_nDeath		= pPlayer->GetResult()->GetTotalResult()->m_nDeath;
	pPopup->m_nWin			= pPlayer->GetResult()->GetTotalResult()->m_nWin;
	pPopup->m_nLose			= pPlayer->GetResult()->GetTotalResult()->m_nLose;
	pPopup->m_nDraw			= pPlayer->GetResult()->GetTotalResult()->m_nDraw;
	ICASTER()->Cast( i_pMemento->GetPlayer(), pPopup );
}

inline void
BuffRoom::onChangeTeam( Memento * i_pMemento )
{
	const IPlayer::E_TEAM::ENUM
	eSourceTeam				= i_pMemento->GetTeam();
	
	IPlayer::E_TEAM::ENUM	eDestTeam;
	if( eSourceTeam == IPlayer::E_TEAM::RED )
	{
		eDestTeam			= IPlayer::E_TEAM::BLUE;
	}
	else
	{
		eDestTeam			= IPlayer::E_TEAM::RED;
	}

	UINT nDestTeam			= 0;
	IPlayer * pPlayer		= i_pMemento->GetRoom()->GetFirstPlayer();
	while( pPlayer != NULL )
	{
		if( pPlayer->GetMemento()->GetTeam() == eDestTeam )
		{
			nDestTeam ++;
		}
		pPlayer				= i_pMemento->GetRoom()->GetNextPlayer();
	}

	if( i_pMemento->GetRoom()->GetOption().GetTeamMax() <= nDestTeam )
	{
		return;
	}

	i_pMemento->SetTeam( eDestTeam );

	namespace				P = ::Packet::Service::Player;
	
	P::SN_ChangeTeamOnStart *
	pNoti					= ::Packet::Builder::Build<P::SN_ChangeTeamOnStart>();
	pNoti->m_nIndex			= i_pMemento->GetPlayer()->GetIndex();
	pNoti->m_byTeam			= i_pMemento->GetTeam();
	ICASTER()->Cast( i_pMemento->GetRoom(), pNoti );

}

inline void
BuffRoom::onChangeTitle( Memento * i_pMemento, PACKET * i_pPacket )
{
	namespace				R = ::Packet::Service::Room;

	if( i_pMemento->GetPlayer() != i_pMemento->GetRoom()->GetCaptain() )
	{
		return;
	}

	R::NN_ChangeTitle *
	pRelay					= static_cast<R::NN_ChangeTitle *>( i_pPacket );
	i_pMemento->GetRoom()->SetName( IRoom::CNAME( pRelay->m_strTitle ) );
	ICASTER()->Cast( i_pMemento->GetRoom(), pRelay );

	R::SN_ChangeTitle *
	pNoti					= ::Packet::Builder::Build<R::SN_ChangeTitle>();
	pNoti->m_nRoomIndex		= i_pMemento->GetRoom()->GetIndex();
	pNoti->Set( pRelay->m_strTitle );
	ICASTER()->Cast( i_pMemento->GetChannel()->GetLobby(), pNoti );

}

inline void
BuffRoom::onChangeCaptain( Memento * i_pMemento, PACKET * i_pPacket )
{
	namespace				R = ::Packet::Service::Room;

	if( i_pMemento->GetPlayer() != i_pMemento->GetRoom()->GetCaptain() )
	{
		R::SA_ChangeCaptain *
		pAck				= ::Packet::Builder::Build<R::SA_ChangeCaptain>();
		pAck->m_byResult	= R::SA_ChangeCaptain::E_RESULT::FAIL_NOT_CAPTAIN;
		ICASTER()->Cast( i_pMemento->GetPlayer(), pAck );
		return;
	}

	R::CQ_ChangeCaptain *
	pReq					= static_cast<R::CQ_ChangeCaptain *>( i_pPacket );

	IPlayer *
	pChangeCaptain			= i_pMemento->GetRoom()->FindPlayer( pReq->m_nPlayerIndex );

	if( pChangeCaptain == NULL )
	{
		R::SA_ChangeCaptain *
		pAck				= ::Packet::Builder::Build<R::SA_ChangeCaptain>();
		pAck->m_byResult	= R::SA_ChangeCaptain::E_RESULT::FAIL_NOT_EXIST;
		ICASTER()->Cast( i_pMemento->GetPlayer(), pAck );
		return;
	}
	if( pChangeCaptain == i_pMemento->GetPlayer() )
	{
		R::SA_ChangeCaptain *
		pAck				= ::Packet::Builder::Build<R::SA_ChangeCaptain>();
		pAck->m_byResult	= R::SA_ChangeCaptain::E_RESULT::FAIL_CAPTAIN_INDEX;
		ICASTER()->Cast( i_pMemento->GetPlayer(), pAck );
		return;
	}

	i_pMemento->GetRoom()->SetCaptain( pChangeCaptain );

	R::SA_ChangeCaptain *
	pAck					= ::Packet::Builder::Build<R::SA_ChangeCaptain>();
	pAck->m_byResult		= R::SA_ChangeCaptain::E_RESULT::SUCCESS;
	ICASTER()->Cast( i_pMemento->GetPlayer(), pAck );

	R::NN_ChangeCaptain *
	pNotiRoom				= ::Packet::Builder::Build<R::NN_ChangeCaptain>();
	pNotiRoom->m_nCaptainIndex
							= i_pMemento->GetRoom()->GetCaptain()->GetIndex();
	ICASTER()->Cast( i_pMemento->GetRoom(), pNotiRoom );

	R::SN_ChangeCaptain *
	pNotiLobby				= ::Packet::Builder::Build<R::SN_ChangeCaptain>();
	pNotiLobby->m_nRoomIndex= i_pMemento->GetRoom()->GetIndex();
	pNotiLobby->SetNick( i_pMemento->GetRoom()->GetCaptain()->GetMemento()->GetStock().GetNick() );
	ICASTER()->Cast( i_pMemento->GetChannel()->GetLobby(), pNotiLobby );
}

inline void
BuffRoom::OnViewLobby( Memento * i_pMemento)
{
	namespace				P = ::Packet::Service::Play;

	P::SA_ViewLobby * pReq	= ::Packet::Builder::Build<P::SA_ViewLobby>();
	pReq->m_byResult		= P::SA_ViewLobby::E_RESULT::SUCCESS;
	pReq->m_nCount			= i_pMemento->GetChannel()->GetLobby()->GetPlayerCount();

	ICASTER()->Cast( i_pMemento->GetPlayer(), pReq );


}

} /* Buff */
} /* State */				} /* Player */				} /* GameServer */