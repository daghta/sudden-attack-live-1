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

		// The missions, see sql/20_quest_persist.sql and
		// Player/State/Login/QuestStore.h. The read is registered to the
		// player; the write to nobody, because it can come from a kill or a
		// match end rather than from a packet, and it answers into the log.
		// A reward is paid by the write, in the same transaction, so there is
		// no separate money query.
		REQ_QUEST_READ,
		REQ_QUEST_WRITE,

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

	// The grade table is 60 rows now (the deployed client's own ladder, see
	// sql/10_level_seed.sql) and the rows come back as one string: about 1820
	// characters today. 2000 left too little room, and a string cut mid-row
	// makes OnLevel abandon the whole table.
	static CULONG			s_nLevelLength
							= 4000;
};

} /* Query */				} /* GameServer */