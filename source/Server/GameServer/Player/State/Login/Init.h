#pragma once

#include "../../IState.h"

namespace GameServer {		namespace Player {			namespace State {
namespace Login {

class Init
:	public					IState
,	public					Singleton<Init>
{
public:
							Init();
	virtual					~Init();

	virtual CBOOL			OnPacket( Memento * i_pMemento, PACKET * i_pPacket );
	virtual void			OnClose( Memento * i_pMemento );

	virtual void			OnResponse( Memento * i_pMemento, IQUERY * i_pQuery );

private:
	// The ticket the site minted is good for this long after it was issued.
	// The stored procedure clamps anything outside 30..600 to its own default.
	enum					{ s_nTicketWindowSeconds = 180, };

	CBOOL					onPreAuthRequest( Memento * i_pMemento, PACKET * i_pPacket );
	CBOOL					onPreAuthProof( Memento * i_pMemento, PACKET * i_pPacket );

	void					refuseLogin( Memento * i_pMemento, const char * i_strText );

	CBOOL					onGamehiLogin( Memento * i_pMemento, PACKET * i_pPacket );
	CBOOL					onNetmarbleLogin( Memento * i_pMemento, PACKET * i_pPacket );

	void					onDevLogin( Memento * i_pMemento, PACKET * i_pPacket );

};
static inline				Init *
INIT()						{ return Init::GetInstance(); }

} /* Login */
} /* State */				} /* Player */				} /* GameServer */