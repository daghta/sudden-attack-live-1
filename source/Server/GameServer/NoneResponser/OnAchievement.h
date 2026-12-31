#pragma once

#include "../INoneResponser.h"

namespace GameServer {		namespace NoneResponser {

// The two achievement queries, see docs/04-achievements.md:
//   REQ_ACH_READ   SP_GS_GM_ACH_CLIENT_R  fills the player's stock, then
//                  sends the four blocks (661..664)
//   REQ_ACH_WRITE  SP_GS_GM_ACH_CLIENT_W  stores the values at match end
class OnAchievement
{
public:
	typedef					::Dispatcher::IQuery
							IQUERY;

public:
							OnAchievement();
	virtual					~OnAchievement();

	static void				OnRead( IQUERY * i_pQuery );
	static void				OnWrite( IQUERY * i_pQuery );

};

} /* NoneResponser */		} /* GameServer */
