#pragma once

#include <time.h>
#include <string.h>
#include "QuestState.h"
#include "QuestList.h"

//
// QuestMgr: every online player's four slots, in memory, keyed by user number.
// Same stage as ClanMgr: the database copy is a later step, so a restart
// clears progress for now. Everything here is pure - no engine types - so the
// rules can be tested without a server.
//
namespace GameServer {		namespace Player {			namespace State {
namespace Login {			namespace QuestMgr {

enum						{ s_nMaxUsers = 256 };

static Quest::User			s_aUsers[ s_nMaxUsers ];
static int					s_nUserCount = 0;

inline int					Today()
{
	return Quest::DayIndex( time( NULL ), QuestList::ResetHour() );
}

inline Quest::User *		Find( const char * i_szUserNo )
{
	if( i_szUserNo == NULL )
	{
		return NULL;
	}
	for( int i = 0; i < s_nUserCount; i++ )
	{
		if( strcmp( s_aUsers[ i ].szUserNo, i_szUserNo ) == 0 )
		{
			return & s_aUsers[ i ];
		}
	}
	return NULL;
}

inline Quest::User *		FindOrCreate( const char * i_szUserNo )
{
	Quest::User *			pUser = Find( i_szUserNo );
	if( pUser != NULL )
	{
		return pUser;
	}
	if( i_szUserNo == NULL || s_nUserCount >= s_nMaxUsers )
	{
		return NULL;
	}

	pUser					= & s_aUsers[ s_nUserCount++ ];
	Quest::Clear( * pUser );
	int						n = 0;
	for( ; i_szUserNo[ n ] != '\0' && n < 20; n++ )
	{
		pUser->szUserNo[ n ] = i_szUserNo[ n ];
	}
	pUser->szUserNo[ n ]	= '\0';
	pUser->nDay				= Today();
	return pUser;
}

inline void					Remove( const char * i_szUserNo )
{
	for( int i = 0; i < s_nUserCount; i++ )
	{
		if( strcmp( s_aUsers[ i ].szUserNo, i_szUserNo ) == 0 )
		{
			s_aUsers[ i ]	= s_aUsers[ s_nUserCount - 1 ];
			s_nUserCount--;
			return;
		}
	}
}

inline void					Reset()
{
	s_nUserCount			= 0;
	memset( s_aUsers, 0, sizeof( s_aUsers ) );
}

//
// Fills the first empty slot with the next mission the player is allowed to
// take. Returns the slot index, or -1 when there is nothing to give.
//
inline int					AssignNext( Quest::User & o_stUser )
{
	int						nSlot = Quest::FindFreeSlot( o_stUser );
	if( nSlot < 0 )
	{
		return -1;
	}

	int						nCount = QuestList::Count();
	const Quest::Definition * pDefs = QuestList::Definitions();

	for( int i = 0; i < nCount; i++ )
	{
		if( pDefs[ i ].bEnabled == false )
		{
			continue;
		}
		if( Quest::Held( o_stUser, pDefs[ i ].nId ) )
		{
			continue;
		}
		if( pDefs[ i ].nReset == Quest::E_RESET::ONCE
			&& Quest::DoneBefore( o_stUser, pDefs[ i ].nId ) )
		{
			continue;
		}
		if( Quest::Assign( o_stUser, nSlot, pDefs[ i ] ) )
		{
			return nSlot;
		}
	}
	return -1;
}

//
// One kill. Objective KILLS always moves, HEADSHOTS only on a head shot.
//
inline int					OnKill( const char * i_szUserNo, bool i_bHeadShot, int i_nMode, int i_nMap )
{
	Quest::User *			pUser = FindOrCreate( i_szUserNo );
	if( pUser == NULL )
	{
		return 0;
	}
	Quest::RollDay( * pUser, QuestList::Definitions(), QuestList::Count(), Today() );

	int						nMoved = Quest::Advance( * pUser, QuestList::Definitions(),
													 QuestList::Count(),
													 Quest::E_OBJECTIVE::KILLS, 1,
													 i_nMode, i_nMap );
	if( i_bHeadShot )
	{
		nMoved			   += Quest::Advance( * pUser, QuestList::Definitions(),
											 QuestList::Count(),
											 Quest::E_OBJECTIVE::HEADSHOTS, 1,
											 i_nMode, i_nMap );
	}
	return nMoved;
}

//
// One finished match, for one player. This is the hook the mission side waits
// on: until a match is started and finished on the real client, nothing here
// has ever run for real.
//
inline int					OnMatchFinished( const char * i_szUserNo, bool i_bWon,
											bool i_bHost, int i_nMode, int i_nMap )
{
	Quest::User *			pUser = FindOrCreate( i_szUserNo );
	if( pUser == NULL )
	{
		return 0;
	}
	Quest::RollDay( * pUser, QuestList::Definitions(), QuestList::Count(), Today() );

	const Quest::Definition * pDefs = QuestList::Definitions();
	int						nCount = QuestList::Count();
	int						nMoved = 0;

	nMoved				   += Quest::Advance( * pUser, pDefs, nCount, Quest::E_OBJECTIVE::MATCHES, 1, i_nMode, i_nMap );
	nMoved				   += Quest::Advance( * pUser, pDefs, nCount, Quest::E_OBJECTIVE::MAP_MATCHES, 1, i_nMode, i_nMap );
	if( i_bWon )
	{
		nMoved			   += Quest::Advance( * pUser, pDefs, nCount, Quest::E_OBJECTIVE::WINS, 1, i_nMode, i_nMap );
	}
	if( i_bHost )
	{
		nMoved			   += Quest::Advance( * pUser, pDefs, nCount, Quest::E_OBJECTIVE::HOST_MATCHES, 1, i_nMode, i_nMap );
	}
	return nMoved;
}

//
// Give up. Frees the slot; a daily mission can be taken again, a once only
// mission cannot (DoneBefore only covers claims, so a give up is allowed to
// come back).
//
inline bool					GiveUp( Quest::User & o_stUser, int i_nQuestId, int * o_pSlot )
{
	int						nSlot = Quest::FindSlotByQuest( o_stUser, i_nQuestId );
	if( nSlot < 0 )
	{
		return false;
	}
	if( o_pSlot != NULL )
	{
		*o_pSlot			= nSlot;
	}
	memset( & o_stUser.aSlot[ nSlot ], 0, sizeof( Quest::Slot ) );
	o_stUser.aSlot[ nSlot ].nState = Quest::E_STATE::EMPTY;
	return true;
}

//
// Claim. Only a DONE slot can be claimed, and the reward is returned to the
// caller, which is what actually moves the money.
//
inline bool					Claim( Quest::User & o_stUser, int i_nQuestId,
								   int * o_pReward, int * o_pSlot )
{
	int						nSlot = Quest::FindSlotByQuest( o_stUser, i_nQuestId );
	if( nSlot < 0 )
	{
		return false;
	}
	Quest::Slot &			stSlot = o_stUser.aSlot[ nSlot ];
	if( stSlot.nState != Quest::E_STATE::DONE )
	{
		return false;
	}

	const Quest::Definition * pDef = QuestList::Find( i_nQuestId );
	if( o_pReward != NULL )
	{
		*o_pReward			= ( pDef != NULL ) ? pDef->nRewardMoney : 0;
	}
	if( o_pSlot != NULL )
	{
		*o_pSlot			= nSlot;
	}

	Quest::MarkDone( o_stUser, i_nQuestId );
	memset( & stSlot, 0, sizeof( stSlot ) );
	stSlot.nState			= Quest::E_STATE::EMPTY;
	return true;
}

} /* QuestMgr */			} /* Login */			} /* State */			} /* Player */			} /* GameServer */
