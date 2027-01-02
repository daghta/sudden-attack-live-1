#pragma once

#include <time.h>
#include <string.h>
#include "QuestState.h"
#include "QuestList.h"

//
// QuestMgr: every online player's four slots, keyed by user number, in memory
// and mirrored to the database through the hook below. The board is read at
// login and written after every change, so a restart no longer clears progress;
// sql/20_quest_persist.sql and QuestStore.h are the other half.
//
// Everything here is still pure - no engine types, no query objects - so the
// rules can be tested without a server: a build that installs nothing has a
// no-op hook, and the standalone test is exactly that build.
//
namespace GameServer {		namespace Player {			namespace State {
namespace Login {			namespace QuestMgr {

//
// The one thing the server does with a board, as a hook rather than a call:
// QuestStore installs Save once, at the first login, and Save writes the board
// and pays a reward in the same stored-procedure call, so the two commit
// together. A function-local static is one instance for the whole program
// however many files include this header, which a plain static would not be.
//
typedef void				( * SAVE_HOOK )( const Quest::User & i_stUser, int i_nPay );

inline SAVE_HOOK &			SaveHook()
{
	static SAVE_HOOK		s_pfn = NULL;
	return					s_pfn;
}

//
// Called after every change to a board, with nothing to pay. Cheap and safe
// when nothing is installed, which is what keeps this header usable on its own.
//
inline void					Touch( const Quest::User & i_stUser )
{
	if( SaveHook() != NULL )
	{
		SaveHook()( i_stUser, 0 );
	}
}

//
// Called with a reward that has actually been earned: the same write, with the
// money in it. It is money in the database, not in the process - the in-memory
// total is rebuilt from GM_RESULT at the next login, so a reward that only
// lived in memory is lost by logging out.
//
inline void					Pay( const Quest::User & i_stUser, int i_nAmount )
{
	if( SaveHook() != NULL )
	{
		SaveHook()( i_stUser, ( i_nAmount > 0 ) ? i_nAmount : 0 );
	}
}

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
//
// Fill every board that has a mission of its own. The client draws one mission
// per board and picks the board from the slot index, so a mission can only go in
// its own category's slot: four Combat missions compete for the Combat board.
//
inline int					AssignNext( Quest::User & o_stUser )
{
	int						nCount = QuestList::Count();
	const Quest::Definition * pDefs = QuestList::Definitions();
	int						nAssigned = 0;

	for( int nCategory = 1; nCategory <= Quest::s_nMaxSlots; nCategory++ )
	{
		int					nSlot = nCategory - 1;
		if( o_stUser.aSlot[ nSlot ].nState != Quest::E_STATE::EMPTY )
		{
			continue;
		}

		for( int i = 0; i < nCount; i++ )
		{
			if( pDefs[ i ].bEnabled == false )
			{
				continue;
			}
			//
			// Display only, or a mission for a different board.
			//
			if( pDefs[ i ].nSlotId <= 0 || pDefs[ i ].nTarget <= 0 )
			{
				continue;
			}
			if( pDefs[ i ].nCategory != nCategory )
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
				nAssigned++;
				break;
			}
		}
	}

	if( nAssigned > 0 )
	{
		Touch( o_stUser );
	}
	return ( nAssigned > 0 ) ? nAssigned : -1;
}

//
// A finished mission does not wait for a claim. The slot board has no claim
// button: the client shows Receive or Forfeit and nothing else, so a mission
// that reaches its target is settled here, its board is freed and the next
// mission of that category can be handed out on the next request.
//
// The payout is recorded, not paid: this server has no wallet in the path
// (LogicObject::Player::Stock holds a nick and a grade and nothing else), so the
// number is logged and the mission is remembered as done.
//
inline int					Settle( Quest::User & o_stUser )
{
	int						nPaid = 0;
	for( int i = 0; i < Quest::s_nMaxSlots; i++ )
	{
		Quest::Slot &		stSlot = o_stUser.aSlot[ i ];
		if( stSlot.nState != Quest::E_STATE::DONE )
		{
			continue;
		}
		nPaid			   += stSlot.nReward;
		Quest::MarkDone( o_stUser, stSlot.nQuestId );
		memset( & stSlot, 0, sizeof( stSlot ) );
		stSlot.nState		= Quest::E_STATE::EMPTY;
	}
	//
	// The reward is paid here, not recorded here, and the payment travels with
	// the write that marks the missions done: one call, one transaction. The
	// slot board has no claim button, so this is the only place a settled
	// mission's money can move, and it used to be dropped on the floor - the
	// total is returned to three callers that all ignore it.
	//
	Pay( o_stUser, nPaid );
	return nPaid;
}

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
	Settle( * pUser );
	return nMoved;
}

//
// One finished match, for one player. This is the hook the mission side waits
// on: until a match is started and finished on the real client, nothing here
// has ever run for real.
//

//
// The bomb events. OnBomb gives the defuse (blue player), OnBombPlanted gives
// the plant (red player). A mission on BOMB_OBJECTIVE moves on either, which is
// what "Bomb Objectives Completed" means on the client's side.
//
inline int					OnBombDefused( const char * i_szUserNo )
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

	nMoved				   += Quest::Advance( * pUser, pDefs, nCount, Quest::E_OBJECTIVE::BOMB_DEFUSED, 1, -1, -1 );
	nMoved				   += Quest::Advance( * pUser, pDefs, nCount, Quest::E_OBJECTIVE::BOMB_OBJECTIVE, 1, -1, -1 );
	Settle( * pUser );
	return nMoved;
}

inline int					OnBombPlanted( const char * i_szUserNo )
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

	nMoved				   += Quest::Advance( * pUser, pDefs, nCount, Quest::E_OBJECTIVE::BOMB_PLANTED, 1, -1, -1 );
	nMoved				   += Quest::Advance( * pUser, pDefs, nCount, Quest::E_OBJECTIVE::BOMB_OBJECTIVE, 1, -1, -1 );
	Settle( * pUser );
	return nMoved;
}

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
	Settle( * pUser );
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
	Touch( o_stUser );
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

	if( o_pReward != NULL )
	{
		*o_pReward			= stSlot.nReward;
	}
	if( o_pSlot != NULL )
	{
		*o_pSlot			= nSlot;
	}

	const int				nReward = stSlot.nReward;

	Quest::MarkDone( o_stUser, i_nQuestId );
	memset( & stSlot, 0, sizeof( stSlot ) );
	stSlot.nState			= Quest::E_STATE::EMPTY;

	//
	// The money moves here, in the database, in the same call that records the
	// mission as done. Quest.cpp used to add it to the in-memory total, which
	// the next login rebuilds from GM_RESULT.
	//
	Pay( o_stUser, nReward );
	return true;
}


} /* QuestMgr */			} /* Login */			} /* State */			} /* Player */			} /* GameServer */
