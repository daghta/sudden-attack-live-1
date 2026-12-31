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