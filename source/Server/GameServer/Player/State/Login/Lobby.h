#pragma once

#include "../../IState.h"
#include "../../../IPlayer.h"
#include "../../../../Share/Packet/Service/Buddy.h"

namespace GameServer {
class IRoom;
} /* GameServer */

namespace GameServer {		namespace Player {			namespace State {
namespace Login {

class Lobby
:	public					IState
,	public					Singleton<Lobby>
{
public:
							Lobby();
	virtual					~Lobby();

	virtual CBOOL			OnPacket( Memento * i_pMemento, PACKET * i_pPacket );
	virtual void			OnClose( Memento * i_pMemento );

	virtual void			OnResponse( Memento * i_pMemento, IQUERY * i_pQuery );

	// Test hooks for a run with no input automation. Both are off unless
	// Config.ini asks for them, and both go through the real handlers: they
	// build the packet the client would have sent and call the same code.
	void					TestCreateRoom( Memento * i_pMemento );
	void					TestStartMatch( Memento * i_pMemento );
	// The clan page is handled from here as well as from Ready, because the
	// Clan button is on the room list and a client can reach that screen
	// before it has joined a channel. Returns TRUE when the command was a
	// clan command.
	CBOOL					OnClanPacket( Memento * i_pMemento, PACKET * i_pPacket );
	// The record screen's four requests (653, 655, 657, 659) arrive on a
	// screen transition, so the state the player is in depends on which
	// screen they left: the lobby, READY, or a room. BuffRoom hands its
	// default branch here the same way it hands the clan commands.
	// Returns TRUE when the command was one of the four.
	CBOOL					OnAchievementPacket( Memento * i_pMemento, PACKET * i_pPacket );
	// The shop (700 enter, 704 exit) is opened from the lobby, from the room
	// list and from inside a room: the client's own 700 says whether it came
	// from training, not which screen it was on, so the same handling is
	// reachable from every state that has a default branch. Returns TRUE when
	// the command was a shop command.
	CBOOL					OnItemPacket( Memento * i_pMemento, PACKET * i_pPacket );

	//
	// the friend list is pushed from Ready::onJoin, after the state is LOBBY,
	// and the offline notice comes from Provider::LogoutProcess, because the
	// client has no message to ask for its list (see Buddy.h).
	//
	void					onBuddySync( Memento * i_pMemento );
	void					onBuddyOffline( Memento * i_pMemento );
	//
	// answered from Player::Provider::OnResponse, not from a state: the
	// friend queries are issued in the lobby and answered after the player
	// has moved on, so a state's OnResponse would drop them.
	//
	void					onBuddyResponse( Memento * i_pMemento, int i_nCode, int i_nRtn, const char * i_pRows, const char * i_strBuddyNo, const char * i_strBuddyNick, int i_nAccept );

private:
	typedef					::LogicObject::Player::Type::E_TEAM
							E_TEAM;

private:
	void					onAwayChannel( Memento * i_pMemento );
	void					onJoinRoom( Memento * i_pMemento, PACKET * i_pPacket );
	void					onQuickJoinRoom( Memento * i_pMemento, PACKET * i_pPacket );
	void					onCreateRoom( Memento * i_pMemento, PACKET * i_pPacket );
	E_TEAM::ENUM			choiceTeam( IRoom * i_pRoom );
	IRoom *					findFreeRoom( Memento * i_pMemento );

	void					onChat( Memento * i_pMemento, PACKET * i_pPacket );
	void					onInfo( Memento * i_pMemento, PACKET * i_pPacket );

	void					onQuickChannel( Memento * i_pMemento, PACKET * i_pPacket );

	// The shop. 700 answers with 702, then the catalogue as 587 + one 588 per
	// row + 589; 704 answers with the exit result. See
	// Share/Packet/Service/Item.h and flows/05-shop.md.
	void					onEnterShop( Memento * i_pMemento );
	void					onExitShop( Memento * i_pMemento, PACKET * i_pPacket );
	void					onBuyItem( Memento * i_pMemento, PACKET * i_pPacket );

	// The clan page. The client opens it with 539 and fills it from 540 and the
	// 541 rows; the rest are the buttons on that page. See Share/Packet/Service/Clan.h and flows/04-clan.md.
	void					onClanEnterPage( Memento * i_pMemento );
	void					onClanExitPage( Memento * i_pMemento, PACKET * i_pPacket );
	void					onClanMemberList( Memento * i_pMemento );
	void					onClanCreate( Memento * i_pMemento, PACKET * i_pPacket );
	void					onClanLeave( Memento * i_pMemento, PACKET * i_pPacket );
	void					onClanInvite( Memento * i_pMemento, PACKET * i_pPacket );
	void					onClanAccept( Memento * i_pMemento, PACKET * i_pPacket );
	void					onClanEffect( Memento * i_pMemento, PACKET * i_pPacket );
	void					onClanKick( Memento * i_pMemento, PACKET * i_pPacket );
	void					onClanMark( Memento * i_pMemento, PACKET * i_pPacket );
	void					onClanName( Memento * i_pMemento, PACKET * i_pPacket );
	void					onClanSearch( Memento * i_pMemento, PACKET * i_pPacket );
	void					castClanInfo( Memento * i_pMemento );

	void					onBuddyAdd( Memento * i_pMemento, PACKET * i_pPacket );
	void					onBuddyInviteAck( Memento * i_pMemento, PACKET * i_pPacket );
	void					onBuddyRemove( Memento * i_pMemento, PACKET * i_pPacket );
	void					sendBuddyList( Memento * i_pMemento, const char * i_pRows );
	void					notifyBuddyPresence( Memento * i_pMemento, const char * i_pRows, unsigned short i_nStatus );
	void					sendBuddyResult( IPlayer * i_pPlayer, unsigned char i_byResult, const char * i_strName );
	void					sendBuddyInvite( IPlayer * i_pPlayer, const char * i_strName );
	void					sendBuddyStatus( IPlayer * i_pPlayer, const char * i_strName, int i_nResult, int i_nIndex, unsigned short i_nStatus );
	void					sendBuddyRemoveResult( IPlayer * i_pPlayer, unsigned char i_byResult, const char * i_strName );
	void					clearBuddyUnknowns( ::Packet::Service::Buddy::SN_Buddy * io_pRow );
	IPlayer *				findBuddyPlayer( const char * i_strUserNo );
	bool					isBuddyOnline( const char * i_strUserNo );

};
static inline				Lobby *
LOBBY()						{ return Lobby::GetInstance(); }

} /* Login */
} /* State */				} /* Player */				} /* GameServer */