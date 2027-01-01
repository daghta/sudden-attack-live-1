#pragma once

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "QuestState.h"

//
// QuestList: the mission definitions, read from Quest.ini next to the server
// executable. Same idea as Shop.ini and Table.ini: nothing about the missions
// is compiled in, so changing a target or a reward is a text edit and a
// restart, and the panel can rewrite the same file later.
//
// File format, one mission per line, pipe separated:
//
//   index|id|objective|target|reward_money|reset|mode|map|enabled
//
//   index       0..14, the client's own order (see Quest.ini)
//   id          250100 + index, the only range the client accepts
//   objective   kills headshots matches wins map_matches host_matches clan friends rank
//   target      how many of the objective before the mission is complete
//   reward      money granted on claim, 0 for none
//   reset       daily weekly once
//   mode        -1 for any game mode, else the mode number
//   map         -1 for any map, else the map index
//   enabled     Y or N
//
// Settings:
//   RESET_HOUR = 0     the hour (server local time) the day rolls over
//
namespace GameServer {		namespace Player {			namespace State {
namespace Login {			namespace QuestList {

enum						{ s_nMaxDefs = 64, s_nLine = 512, s_nPath = 260 };

static Quest::Definition	s_aDefs[ s_nMaxDefs ];
static int					s_nDefCount		= 0;
static int					s_nResetHour	= 0;
static bool					s_bLoaded		= false;
static char					s_szError[ 320 ] = { 0 };
static char					s_szPath[ s_nPath ] = { 0 };

inline int					ParseObjective( const char * i_szName )
{
	static const char *		s_aNames[ Quest::E_OBJECTIVE::__MAX__ ] = {
		"kills", "headshots", "matches", "wins",
		"map_matches", "host_matches", "clan", "friends", "rank",
		"bomb_defused", "bomb_planted", "bomb_objective",
	};
	for( int i = 0; i < Quest::E_OBJECTIVE::__MAX__; i++ )
	{
		if( strcmp( i_szName, s_aNames[ i ] ) == 0 )
		{
			return i;
		}
	}
	return -1;
}

inline int					ParseReset( const char * i_szName )
{
	if( strcmp( i_szName, "daily"  ) == 0 ) return Quest::E_RESET::DAILY;
	if( strcmp( i_szName, "weekly" ) == 0 ) return Quest::E_RESET::WEEKLY;
	if( strcmp( i_szName, "once"   ) == 0 ) return Quest::E_RESET::ONCE;
	return -1;
}

//
// One line. Returns true when the line added a definition.
//
inline bool					ParseLine( const char * i_szLine )
{
	if( i_szLine == NULL )
	{
		return false;
	}

	char					szLine[ s_nLine ];
	int						n = 0;
	for( ; i_szLine[ n ] != '\0' && n < s_nLine - 1; n++ )
	{
		szLine[ n ]			= i_szLine[ n ];
	}
	szLine[ n ]				= '\0';

	char *					p = szLine;
	while( *p == ' ' || *p == '\t' )
	{
		p++;
	}
	if( *p == '\0' || *p == '#' || *p == '\r' || *p == '\n' )
	{
		return false;
	}

	//
	// KEY = value
	//
	char *					pEq = strchr( p, '=' );
	if( pEq != NULL && strchr( p, '|' ) == NULL )
	{
		char				szKey[ 64 ];
		int					k = 0;
		for( char * q = p; q < pEq && k < 63; q++ )
		{
			if( *q != ' ' && *q != '\t' )
			{
				szKey[ k++ ] = *q;
			}
		}
		szKey[ k ]			= '\0';
		int					nValue = atoi( pEq + 1 );
		if( strcmp( szKey, "RESET_HOUR" ) == 0 )
		{
			if( nValue < 0 ) nValue = 0;
			if( nValue > 23 ) nValue = 23;
			s_nResetHour	= nValue;
		}
		return false;
	}

	char *					aField[ 13 ];
	int						nField = 0;
	aField[ nField++ ]		= p;
	for( char * q = p; *q != '\0' && nField < 13; q++ )
	{
		if( *q == '|' )
		{
			*q				= '\0';
			aField[ nField++ ] = q + 1;
		}
		else if( *q == '\r' || *q == '\n' )
		{
			*q				= '\0';
			break;
		}
	}
	if( nField < 9 || s_nDefCount >= s_nMaxDefs )
	{
		return false;
	}

	Quest::Definition		stDef;
	memset( & stDef, 0, sizeof( stDef ) );

	stDef.nIndex			= atoi( aField[ 0 ] );
	stDef.nId				= atoi( aField[ 1 ] );
	stDef.nObjective		= ParseObjective( aField[ 2 ] );
	stDef.nTarget			= atoi( aField[ 3 ] );
	stDef.nRewardMoney		= atoi( aField[ 4 ] );
	stDef.nReset			= ParseReset( aField[ 5 ] );
	stDef.nMode				= atoi( aField[ 6 ] );
	stDef.nMap				= atoi( aField[ 7 ] );
	stDef.bEnabled			= ( aField[ 8 ][ 0 ] == 'Y' || aField[ 8 ][ 0 ] == 'y' );

	if( nField >= 10 )
	{
		strncpy( stDef.szTitle, aField[ 9 ], sizeof( stDef.szTitle ) - 1 );
	}
	if( nField >= 11 )
	{
		strncpy( stDef.szDesc, aField[ 10 ], sizeof( stDef.szDesc ) - 1 );
	}
	if( nField >= 12 )
	{
		stDef.nSlotId		= atoi( aField[ 11 ] );
	}
	if( nField >= 13 )
	{
		stDef.nCategory		= atoi( aField[ 12 ] );
	}

	if( stDef.nObjective < 0 || stDef.nReset < 0 )
	{
		return false;
	}
	if( Quest::IsKnownIdRange( stDef.nId ) == false )
	{
		return false;
	}
	if( stDef.nTarget < 0 )
	{
		stDef.nTarget		= 0;
	}
	//
	// A slot id is only meaningful inside the block 722 accepts, and only when
	// the mission can actually be counted: a display row keeps zero.
	//
	if( stDef.nSlotId < 250100 || stDef.nSlotId > 250299 )
	{
		stDef.nSlotId		= 0;
	}
	if( stDef.nTarget <= 0 )
	{
		stDef.nSlotId		= 0;
	}
	//
	// A category outside the four boards, or a row with no slot id, is display
	// only.
	//
	if( stDef.nCategory < 1 || stDef.nCategory > 4 || stDef.nSlotId <= 0 )
	{
		stDef.nCategory		= 0;
		stDef.nSlotId		= 0;
	}

	s_aDefs[ s_nDefCount++ ] = stDef;
	return true;
}

inline void					ParseBuffer( const char * i_szBuffer )
{
	s_nDefCount				= 0;
	const char *			p = i_szBuffer;
	char					szLine[ s_nLine ];
	int						n = 0;
	for( ;; )
	{
		char				c = *p++;
		if( c == '\n' || c == '\0' )
		{
			szLine[ n ]		= '\0';
			ParseLine( szLine );
			n				= 0;
			if( c == '\0' )
			{
				break;
			}
		}
		else if( n < s_nLine - 1 )
		{
			szLine[ n++ ]	= c;
		}
	}
	s_bLoaded				= true;
}

inline void					EnsureLoaded()
{
	if( s_bLoaded )
	{
		return;
	}
	s_bLoaded				= true;

#ifdef _WIN32
	::GetModuleFileNameA( NULL, s_szPath, s_nPath );
	char *					pSlash = strrchr( s_szPath, '\\' );
	if( pSlash != NULL )
	{
		pSlash[ 1 ]			= '\0';
	}
	strncat( s_szPath, "Quest.ini", s_nPath - strlen( s_szPath ) - 1 );
#else
	strcpy( s_szPath, "Quest.ini" );
#endif

	FILE *					pFile = fopen( s_szPath, "rb" );
	if( pFile == NULL )
	{
		snprintf( s_szError, sizeof( s_szError ), "Quest.ini not found at %s", s_szPath );
		return;
	}
	fseek( pFile, 0, SEEK_END );
	long					nSize = ftell( pFile );
	fseek( pFile, 0, SEEK_SET );
	if( nSize <= 0 || nSize > 64 * 1024 )
	{
		fclose( pFile );
		snprintf( s_szError, sizeof( s_szError ), "Quest.ini size %ld out of range", nSize );
		return;
	}
	char *					pBuffer = static_cast< char * >( malloc( nSize + 1 ) );
	if( pBuffer == NULL )
	{
		fclose( pFile );
		return;
	}
	size_t					nRead = fread( pBuffer, 1, nSize, pFile );
	pBuffer[ nRead ]		= '\0';
	fclose( pFile );

	ParseBuffer( pBuffer );
	free( pBuffer );
}

inline int					Count()
{
	EnsureLoaded();
	return s_nDefCount;
}

inline const Quest::Definition *
							At( int i_nIndex )
{
	EnsureLoaded();
	if( i_nIndex < 0 || i_nIndex >= s_nDefCount )
	{
		return NULL;
	}
	return & s_aDefs[ i_nIndex ];
}

inline const Quest::Definition *
							Find( int i_nId )
{
	EnsureLoaded();
	for( int i = 0; i < s_nDefCount; i++ )
	{
		if( s_aDefs[ i ].nId == i_nId )
		{
			return & s_aDefs[ i ];
		}
	}
	return NULL;
}

inline const Quest::Definition *
							Definitions()
{
	EnsureLoaded();
	return s_aDefs;
}

inline int					ResetHour()
{
	EnsureLoaded();
	return s_nResetHour;
}

inline const char *			GetError()
{
	return s_szError;
}

inline const char *			GetPath()
{
	return s_szPath;
}

} /* QuestList */			} /* Login */			} /* State */			} /* Player */			} /* GameServer */
