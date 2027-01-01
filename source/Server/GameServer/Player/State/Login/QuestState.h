#pragma once

#include <time.h>
#include <string.h>

//
// Quest state machine. No engine types in here on purpose: the same header is
// compiled by the server and by the standalone test, so the progress and reset
// rules are proven without a running server or a client.
//
// The four slot limit is the client's, not ours: every quest routine in
// CShell.dll bounds its slot with `cmp esi,3 / ja` (0x100ada1a, 0x100adada,
// 0x100adbca, 0x100adc3e), and the panel reads a 4 entry table at 0x10398470.
//
namespace GameServer {		namespace Player {			namespace State {
namespace Login {			namespace Quest {

enum						{ s_nMaxSlots = 4 };
enum						{ s_nMaxDone = 32 };

//
// The client refuses a quest id outside 250100..250599: 0x100ada2c does
// `lea eax,[ecx-0x3d0f4]; cmp eax,0x1f3` and 0x101e79e1 does the same one
// higher on the id it reconstructs. Everything we send stays inside it.
//
enum						{ s_nQuestIdBase = 250100, s_nQuestIdMax = 250599 };

struct E_OBJECTIVE {		enum ENUM {
	KILLS					= 0,
	HEADSHOTS,
	MATCHES,
	WINS,
	MAP_MATCHES,
	HOST_MATCHES,
	CLAN_JOIN,
	FRIENDS,
	RANK,
	__MAX__,
}; /* ENUM */				}; /* E_OBJECTIVE */

struct E_RESET {			enum ENUM {
	DAILY					= 0,
	WEEKLY,
	ONCE,
	__MAX__,
}; /* ENUM */				}; /* E_RESET */

struct E_STATE {			enum ENUM {
	EMPTY					= 0,
	ACTIVE					= 1,
	DONE					= 2,	// target reached, waiting for the player to claim
	CLAIMED					= 3,	// claimed, slot goes back to EMPTY
}; /* ENUM */				}; /* E_STATE */

//
// One row of Quest.ini.
//
struct Definition
{
	int						nIndex;			// 0..14, the client's own order
	int						nId;			// 250100 + nIndex
	int						nObjective;		// E_OBJECTIVE
	int						nTarget;
	int						nRewardMoney;
	int						nReset;			// E_RESET
	int						nMode;			// -1 any, else E_MODE
	int						nMap;			// -1 any, else map index
	bool					bEnabled;
};

struct Slot
{
	int						nQuestId;
	int						nCurrent;
	int						nTarget;
	int						nState;
};

//
// A user's four slots plus the bookkeeping the reset needs. Kept as a plain
// struct so it can live in a fixed array and in a test.
//
struct User
{
	char					szUserNo[ 21 ];
	int						nDay;			// server day index of the last reset
	int						nSlotCount;
	Slot					aSlot[ s_nMaxSlots ];
	int						nDoneCount;
	int						aDone[ s_nMaxDone ];
};

inline void					Clear( User & o_stUser )
{
	o_stUser.szUserNo[ 0 ]	= '\0';
	o_stUser.nDay			= 0;
	o_stUser.nSlotCount		= s_nMaxSlots;
	o_stUser.nDoneCount		= 0;
	memset( o_stUser.aSlot, 0, sizeof( o_stUser.aSlot ) );
	memset( o_stUser.aDone, 0, sizeof( o_stUser.aDone ) );
}

//
// The server's own day boundary, not the client's: nothing in CShell.dll
// counts days. "Win matches on the current server day" is our clock.
//
inline int					DayIndex( time_t i_tNow, int i_nResetHour )
{
	long long				nShifted = static_cast< long long >( i_tNow )
									- static_cast< long long >( i_nResetHour ) * 3600;
	if( nShifted < 0 )
	{
		nShifted			= 0;
	}
	return static_cast< int >( nShifted / 86400 );
}

inline bool					Held( const User & i_stUser, int i_nQuestId )
{
	for( int i = 0; i < s_nMaxSlots; i++ )
	{
		if( i_stUser.aSlot[ i ].nState != E_STATE::EMPTY
			&& i_stUser.aSlot[ i ].nQuestId == i_nQuestId )
		{
			return true;
		}
	}
	return false;
}

inline bool					DoneBefore( const User & i_stUser, int i_nQuestId )
{
	for( int i = 0; i < i_stUser.nDoneCount; i++ )
	{
		if( i_stUser.aDone[ i ] == i_nQuestId )
		{
			return true;
		}
	}
	return false;
}

inline void					MarkDone( User & o_stUser, int i_nQuestId )
{
	if( DoneBefore( o_stUser, i_nQuestId ) )
	{
		return;
	}
	if( o_stUser.nDoneCount < s_nMaxDone )
	{
		o_stUser.aDone[ o_stUser.nDoneCount++ ] = i_nQuestId;
	}
}

inline int					FindSlotByQuest( const User & i_stUser, int i_nQuestId )
{
	for( int i = 0; i < s_nMaxSlots; i++ )
	{
		if( i_stUser.aSlot[ i ].nState != E_STATE::EMPTY
			&& i_stUser.aSlot[ i ].nQuestId == i_nQuestId )
		{
			return i;
		}
	}
	return -1;
}

inline int					FindFreeSlot( const User & i_stUser )
{
	for( int i = 0; i < s_nMaxSlots; i++ )
	{
		if( i_stUser.aSlot[ i ].nState == E_STATE::EMPTY )
		{
			return i;
		}
	}
	return -1;
}

//
// Puts a definition into a slot. The slot number is the client's (0..3), and
// every packet sends it 1 based.
//
inline bool					Assign( User & o_stUser, int i_nSlot, const Definition & i_stDef )
{
	if( i_nSlot < 0 || i_nSlot >= s_nMaxSlots )
	{
		return false;
	}
	if( i_stDef.bEnabled == false )
	{
		return false;
	}
	if( Held( o_stUser, i_stDef.nId ) )
	{
		return false;
	}
	if( i_stDef.nReset == E_RESET::ONCE && DoneBefore( o_stUser, i_stDef.nId ) )
	{
		return false;
	}

	Slot &					stSlot = o_stUser.aSlot[ i_nSlot ];
	stSlot.nQuestId			= i_stDef.nId;
	stSlot.nCurrent			= 0;
	stSlot.nTarget			= i_stDef.nTarget > 0 ? i_stDef.nTarget : 1;
	stSlot.nState			= E_STATE::ACTIVE;
	return true;
}

//
// One event of one objective type for one user. Every active slot whose
// objective matches moves, so two slots of the same kind both advance.
//
inline int					Advance( User & o_stUser,
								  const Definition * i_pDefs, int i_nDefCount,
								  int i_nObjective, int i_nAmount,
								  int i_nMode, int i_nMap )
{
	int						nMoved = 0;
	for( int i = 0; i < s_nMaxSlots; i++ )
	{
		Slot &				stSlot = o_stUser.aSlot[ i ];
		if( stSlot.nState != E_STATE::ACTIVE )
		{
			continue;
		}

		const Definition *	pDef = NULL;
		for( int d = 0; d < i_nDefCount; d++ )
		{
			if( i_pDefs[ d ].nId == stSlot.nQuestId )
			{
				pDef			= & i_pDefs[ d ];
				break;
			}
		}
		if( pDef == NULL || pDef->nObjective != i_nObjective )
		{
			continue;
		}
		if( pDef->nMode >= 0 && i_nMode >= 0 && pDef->nMode != i_nMode )
		{
			continue;
		}
		if( pDef->nMap >= 0 && i_nMap >= 0 && pDef->nMap != i_nMap )
		{
			continue;
		}

		stSlot.nCurrent		+= i_nAmount;
		if( stSlot.nCurrent >= stSlot.nTarget )
		{
			stSlot.nCurrent	= stSlot.nTarget;
			stSlot.nState	= E_STATE::DONE;
		}
		nMoved++;
	}
	return nMoved;
}

//
// Called whenever a user is touched. Daily slots go back to zero on a new
// server day; claimed and done slots are cleared so the slot can be reused.
//
inline bool					RollDay( User & o_stUser,
								 const Definition * i_pDefs, int i_nDefCount,
								 int i_nToday )
{
	if( o_stUser.nDay == i_nToday )
	{
		return false;
	}

	bool					bChanged = o_stUser.nDay != 0;
	o_stUser.nDay			= i_nToday;

	for( int i = 0; i < s_nMaxSlots; i++ )
	{
		Slot &				stSlot = o_stUser.aSlot[ i ];
		if( stSlot.nState == E_STATE::EMPTY )
		{
			continue;
		}

		const Definition *	pDef = NULL;
		for( int d = 0; d < i_nDefCount; d++ )
		{
			if( i_pDefs[ d ].nId == stSlot.nQuestId )
			{
				pDef			= & i_pDefs[ d ];
				break;
			}
		}
		if( pDef == NULL )
		{
			stSlot.nState	= E_STATE::EMPTY;
			bChanged		= true;
			continue;
		}

		if( pDef->nReset == E_RESET::DAILY )
		{
			if( stSlot.nState == E_STATE::DONE )
			{
				MarkDone( o_stUser, stSlot.nQuestId );
			}
			stSlot.nCurrent	= 0;
			stSlot.nState	= E_STATE::ACTIVE;
			bChanged		= true;
		}
	}
	return bChanged;
}

} /* Quest */				} /* Login */				} /* State */				} /* Player */				} /* GameServer */
