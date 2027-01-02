#pragma once

#include "../../IState.h"
#include "../../../IPlayer.h"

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
	// The shop answer. SP_GS_ITEM_BUY is asynchronous, so the client's 708 is
	// built where the procedure's result is in hand - Player/Provider.cpp's
	// OnResponse - and that file calls this.
	void					onBuyAnswer( Memento * i_pMemento, int i_nResult, __int64 i_llMoney );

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
	bool					requestItemBuy( Memento * i_pMemento, int i_nItemIndex, int i_nPeriod, __int64 i_llPrice );

	// mission side, Quest.cpp
	void					onQuestClose( Memento * i_pMemento );
	void					onQuestRecord( Memento * i_pMemento, PACKET * i_pPacket );
	void					onQuestAccept( Memento * i_pMemento, PACKET * i_pPacket );
	void					onQuestGiveUp( Memento * i_pMemento, PACKET * i_pPacket );
	void					onQuestComplete( Memento * i_pMemento, PACKET * i_pPacket );
	void					sendQuestAssigned( Memento * i_pMemento, int i_nSlot );
	void					sendQuestBoards( Memento * i_pMemento );
	void					sendQuestRecord( Memento * i_pMemento, int i_nSlot );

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

};
static inline				Lobby *
LOBBY()						{ return Lobby::GetInstance(); }

} /* Login */
} /* State */				} /* Player */				} /* GameServer */