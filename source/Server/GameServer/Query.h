#pragma once

#include "../System.h"

namespace GameServer {		namespace Query {

struct Session
{
	struct E_CODE {			enum ENUM {
		REQ_LOGIN			= 100,
		REQ_LOGIN_NETMARBLE,
		REQ_NICK,
		REQ_CHARACTER,
		NOT_LOGOUT,
		// The launch ticket for the address a connection comes from. Asked for
		// once, on 113, before the session has an account.
		REQ_TICKET,

	}; /* ENUM */			}; /* E_CODE */
};

struct Result
{
	struct E_CODE {			enum ENUM {
		REQ_READ			= 200,
		REQ_RECORD,
		REQ_GAME,
		// The achievement values the revo client shows: read once when the
		// player reaches READY, written back at match end.
		// See docs/04-achievements.md.
		REQ_ACH_READ,
		REQ_ACH_WRITE,

		// The clan store's persistence, see flows/04-clan.md and
		// sql/18_clan.sql. One code per stored procedure; the answers are
		// read in NoneResponser/OnClan.
		REQ_CLAN_INFO_READ,
		REQ_CLAN_MEMBER_READ,
		REQ_CLAN_CREATE,
		REQ_CLAN_JOIN,
		REQ_CLAN_LEAVE,
		REQ_CLAN_KICK,
		REQ_CLAN_SEARCH,
		REQ_CLAN_MARK,
		REQ_CLAN_NAME,
		// The shop purchase. SP_GS_ITEM_BUY (sql/19_item_owned.sql) checks the
		// money in GM_RESULT, deducts it and records the owned item in one
		// transaction, so a crash cannot charge a player for nothing. The
		// answer is read in Player/Provider.cpp's OnResponse: every query in
		// this server is asynchronous.
		REQ_ITEM_BUY,

	}; /* ENUM */			}; /* E_CODE */
};

struct Server
{
	struct E_CODE {			enum ENUM {
		REQ_START			= 300,
		REQ_LEVEL,
		NOT_CONNECTIONS,

		REQ_RANK,
	}; /* ENUM */			}; /* E_CODE */

	static CULONG			s_nLevelLength
							= 2000;
};

} /* Query */				} /* GameServer */