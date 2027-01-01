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

//
// Two id blocks exist in his GameText.xml and they are not interchangeable:
//
//   250100..250599  the old daily mission block. 722/724 validate the id
//                   against exactly this range (0x100ada2c, 0x101e79e1) and
//                   the client then reads four consecutive rows from it
//                   (name, short name, "%d" format, description) at
//                   0x100adf60, so a 2501xx id is what those packets accept.
//   401100..401129  the REVO quest catalog, fifteen quests, two rows each
//                   (title, description) at 401100 + 2*(i-1). The quest panel
//                   at 0x1002b9xx reads these (0x1002bac3, base 0x61ecc).
//
// Both are accepted here so either catalog can be loaded; which one the
// packets can actually deliver is a separate question, see the README.
//
inline bool					IsKnownIdRange( int i_nId )
{
	if( i_nId >= 250100 && i_nId <= 250599 ) return true;
	if( i_nId >= 401100 && i_nId <= 401199 ) return true;
	return false;
}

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
	BOMB_DEFUSED,			// OnBomb, the blue player who defused
	BOMB_PLANTED,			// OnBombPlanted, the red player who planted
	BOMB_OBJECTIVE,			// either of the two, counted together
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
	int						nIndex;			// 0..14, the panel order
	int						nId;			// the catalogue id, 401100 + 2*index
	//
	// The id the client is given in 722, from its own 2501xx block. Zero means
	// the mission cannot go in a slot: it is display only. Only blocks whose
	// progress text is %d only may appear here - the client dies on a %s fed a
	// number (250300 took the process down, 250200 survived).
	//
	int						nSlotId;
	//
	// Which of the four boards the mission belongs to: 1 Combat, 2 Intelligence,
	// 3 Recon, 4 Black Ops. The client picks the board from the slot index in
	// the assignment packet, not from the id, so this is what decides where a
	// mission appears. Zero means display only, never assigned.
	//
	int						nCategory;
	int						nObjective;		// E_OBJECTIVE
	int						nTarget;
	int						nRewardMoney;
	int						nReset;			// E_RESET
	int						nMode;			// -1 any, else E_MODE
	int						nMap;			// -1 any, else map index
	bool					bEnabled;
	//
	// The wording the panel shows. It travels in packet 742, not from
	// GameText, so these two are the mission's real text on screen.
	//
	char					szTitle[ 97 ];
	char					szDesc[ 271 ];
};

struct Slot
{
	int						nQuestId;
	int						nSlotId;			// the 2501xx id sent in 722
	int						nCategory;			// which board this mission belongs to
	int						nCurrent;
	int						nTarget;
	int						nState;
	//
	// The reward is copied into the slot when the mission is handed out, not
	// looked up again when it is claimed: editing Quest.ini while a mission is
	// running must not change what the player was promised, and a mission
	// removed from the file must still pay out.
	//
	int						nReward;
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


//
// The 691 text blob. Pure string building, so the test can assert it byte for
// byte without a server.
//
// Nine header integers, then one row per mission in catalog order for as long
// as the mission has progress. The client requires the first value of a row to
// be greater than zero (0x10029740), and rows are written positionally into
// 0x10303c48 (0x10029823), so a mission with no progress stops the list: the
// rows after it cannot be described in this packet.
//
//
// Nothing sends this any more: the client has no window that draws the blob.
// Kept with its test because the layout is proven and documented here.
//
enum						{ s_nStateHeaderCount = 9, s_nStateFieldsPerRow = 6,
							  s_nStateRowCount = 15, s_nStateTextSize = 0x280 };

inline int					AppendInt( char * o_pszOut, int i_nSize, int i_nLen, int i_nValue )
{
	char					szDigits[ 12 ];
	int						nDigits = 0;
	unsigned int			nValue = ( i_nValue < 0 ) ? 0u : static_cast< unsigned int >( i_nValue );
	do
	{
		szDigits[ nDigits++ ] = static_cast< char >( '0' + ( nValue % 10u ) );
		nValue /= 10u;
	}
	while( nValue != 0u && nDigits < 10 );

	if( i_nLen + nDigits + 1 > i_nSize )
	{
		return -1;
	}
	for( int i = 0; i < nDigits; i++ )
	{
		o_pszOut[ i_nLen + i ] = szDigits[ nDigits - 1 - i ];
	}
	o_pszOut[ i_nLen + nDigits ] = ',';
	return i_nLen + nDigits + 1;
}

//
// 0x10303c48 + 8 indexes the client's own status table at 0x1025def8, which
// holds 401003..401007, and the draw path treats 0 and 2 alike (0x1002a497).
// Which of the five texts each index shows is not established: ACTIVE maps to
// 0 and DONE to 2 because those are the two the draw path handles as ordinary
// rows.
//
inline int					StateIndex( int i_nState )
{
	if( i_nState == E_STATE::DONE )		return 2;
	if( i_nState == E_STATE::CLAIMED )	return 2;
	return 0;
}

inline int					BuildStateBlob( const User & i_stUser,
										   const Definition * i_pDefs, int i_nDefCount,
										   char * o_pszOut, int i_nSize )
{
	int						nLen = 0;
	for( int i = 0; i < s_nStateHeaderCount; i++ )
	{
		nLen = AppendInt( o_pszOut, i_nSize, nLen, 0 );
		if( nLen < 0 ) return 0;
	}

	int						nRows = 0;
	for( int i = 0; i < i_nDefCount && i < s_nStateRowCount; i++ )
	{
		const Slot *		pSlot = NULL;
		for( int s = 0; s < s_nMaxSlots; s++ )
		{
			if( i_stUser.aSlot[ s ].nQuestId == i_pDefs[ i ].nId
				&& i_stUser.aSlot[ s ].nState != E_STATE::EMPTY )
			{
				pSlot		= & i_stUser.aSlot[ s ];
				break;
			}
		}
		//
		// No slot, or no progress yet, or a mission the server cannot count:
		// the client cannot be told about this row or any row after it, so
		// the list ends here. The uncountable missions sit at the end of
		// Quest.ini for exactly that reason.
		//
		if( i_pDefs[ i ].nTarget <= 0 )
		{
			break;
		}
		if( pSlot == NULL || pSlot->nCurrent <= 0 )
		{
			break;
		}

		int					aField[ s_nStateFieldsPerRow ];
		aField[ 0 ]			= pSlot->nCurrent;
		aField[ 1 ]			= pSlot->nTarget;
		aField[ 2 ]			= StateIndex( pSlot->nState );
		aField[ 3 ]			= pSlot->nReward;
		aField[ 4 ]			= 0;
		aField[ 5 ]			= 0;

		for( int f = 0; f < s_nStateFieldsPerRow; f++ )
		{
			nLen = AppendInt( o_pszOut, i_nSize, nLen, aField[ f ] );
			if( nLen < 0 )
			{
				o_pszOut[ 0 ] = '\0';
				return 0;
			}
		}
		nRows++;
	}

	o_pszOut[ nLen ]		= '\0';
	return nLen;
}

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
	stSlot.nSlotId			= i_stDef.nSlotId;
	stSlot.nCategory		= i_stDef.nCategory;
	stSlot.nCurrent			= 0;
	//
	// A target of 0 means the mission cannot be counted yet: it is shown, and
	// it never advances and never completes. That is honest - better a mission
	// sitting at zero than a number we made up.
	//
	stSlot.nTarget			= i_stDef.nTarget > 0 ? i_stDef.nTarget : 0;
	stSlot.nState			= E_STATE::ACTIVE;
	stSlot.nReward			= i_stDef.nRewardMoney;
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
		if( stSlot.nTarget <= 0 )
		{
			continue;			// nothing feeds this mission yet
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
