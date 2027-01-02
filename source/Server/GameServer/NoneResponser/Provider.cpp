#include "StdAfx.h"

#include "./Provider.h"

#include "../Query.h"

#include "./OnServerStart.h"
#include "./OnServerConnections.h"
#include "./OnLevel.h"
#include "./OnResult.h"
#include "./OnGame.h"
#include "./OnLogout.h"
#include "./OnRank.h"
#include "./OnAchievement.h"
#include "./OnClan.h"
#include "./OnItem.h"
#include "../Player/State/Login/QuestStore.h"

namespace GameServer {		namespace NoneResponser {

Provider::Provider()
{
	this->install();
}

Provider::~Provider()
{
	this->uninstall();
}

void
Provider::OnResponse( IQUERY * i_pQuery )
{
	switch( i_pQuery->GetCode() )
	{
	case Query::Server::E_CODE::REQ_START:
		OnServerStart::OnResponse( i_pQuery );
		return;

	case Query::Server::E_CODE::REQ_LEVEL :
		OnLevel::OnResponse( i_pQuery );
		return;

	case Query::Server::E_CODE::NOT_CONNECTIONS:
		OnServerConnections::OnResponse( i_pQuery );
		return;

	case Query::Server::E_CODE::REQ_RANK :
		OnRank::OnResponse( i_pQuery );
		return;

	case Query::Result::E_CODE::REQ_RECORD :
		OnResult::OnResponse( i_pQuery );
		return;

	case Query::Result::E_CODE::REQ_GAME :
		OnGame::OnResponse( i_pQuery );
		return;

	case Query::Result::E_CODE::REQ_ACH_READ :
		OnAchievement::OnRead( i_pQuery );
		return;

	case Query::Result::E_CODE::REQ_ACH_WRITE :
		OnAchievement::OnWrite( i_pQuery );
		return;

	// The mission board is written with nobody registered, because the write
	// can come from a kill or a match end rather than from a packet, and it
	// has no answer a player needs. See Player/State/Login/QuestStore.h.
	case Query::Result::E_CODE::REQ_QUEST_WRITE :
		::GameServer::Player::State::Login::QuestStore::OnSaved( i_pQuery );
		return;

	case Query::Result::E_CODE::REQ_ITEM_OWNED_READ :
		OnItem::OnOwned( i_pQuery );
		return;

	case Query::Result::E_CODE::REQ_CLAN_INFO_READ :
		OnClan::OnInfo( i_pQuery );
		return;

	case Query::Result::E_CODE::REQ_CLAN_MEMBER_READ :
		OnClan::OnMember( i_pQuery );
		return;

	case Query::Result::E_CODE::REQ_CLAN_CREATE :
		OnClan::OnCreate( i_pQuery );
		return;

	case Query::Result::E_CODE::REQ_CLAN_JOIN :
		OnClan::OnJoin( i_pQuery );
		return;

	case Query::Result::E_CODE::REQ_CLAN_LEAVE :
		OnClan::OnLeave( i_pQuery );
		return;

	case Query::Result::E_CODE::REQ_CLAN_KICK :
		OnClan::OnKick( i_pQuery );
		return;

	case Query::Result::E_CODE::REQ_CLAN_SEARCH :
		OnClan::OnSearch( i_pQuery );
		return;

	case Query::Result::E_CODE::REQ_CLAN_MARK :
		OnClan::OnMark( i_pQuery );
		return;

	case Query::Result::E_CODE::REQ_CLAN_NAME :
		OnClan::OnName( i_pQuery );
		return;

	case Query::Session::E_CODE::NOT_LOGOUT :
		OnLogout::OnResponse( i_pQuery );
		return;

	default:
		DEBUG_BREAK;
		break;
	}

}

} /* NoneResponser */		} /* GameServer */