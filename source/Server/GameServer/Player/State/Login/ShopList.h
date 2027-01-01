#pragma once

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

//
// ShopList - the catalogue the server sends to the client, read from Shop.ini
// next to the server executable.
//
// Nothing about the catalogue is compiled in: which weapons are sold, for how
// long and at what price are all in the file, so the owner can change a price
// without a rebuild.
//
// File format, one thing per line:
//
//   # comment
//   class1|class2|itemIndex|periodDays|default|buy|price|sort
//
// class1    w = weapon (only weapons are sold in step 1)
// class2    PW primary, SW secondary, KN knife, ET etc. The client maps these
//           with CNetwork::GetWeaponClass and places the row in that tab, so a
//           wrong pair puts the row in the wrong place or nowhere.
// itemIndex the weapon's section number in the client's own WEAPONS.TXT. This
//           is the number the client resolves to a name, a model and an icon;
//           an index it does not know cannot be drawn. The valid set is the
//           one in sql/07_weapon_map.sql, generated from that file, and a row
//           outside it is dropped and reported rather than sent.
// periodDays how long the item lasts, in days. One row per period, because the
//           period is part of the price key: four periods is four rows.
// default   Y = every player owns it without buying it (not used in step 1)
// buy       Y = the player may buy it
// price     in money
// sort      the order the client draws the rows in
//
namespace ShopList {

enum						{ s_nMaxRows = 512, s_nMaxErrors = 32, s_nMaxErrorLen = 160 };

struct Row
{
	char					cClass1;
	char					szClass2[ 3 ];
	int						nItemIndex;
	int						nPeriod;
	bool					bDefault;
	bool					bOnSale;
	int						nPrice;
	int						nSort;
};

//
// The weapon indexes that exist in the client's WEAPONS.TXT, taken from
// sql/07_weapon_map.sql (75 sections in the file, 71 mapped to an item id).
// The four that file does not map - 20, 21, 67, 73 - are left out on purpose:
// no row may name an index the client's own weapon manager is not known to
// hold. Regenerate this list from the SQL if that file changes.
//
inline const int *			KnownIndexes( int & o_nCount )
{
	static const int		s_aIndex[] =
	{
		 0,  1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14, 15, 16,
		17, 18, 19, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35,
		36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52,
		53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63, 64, 65, 66, 68, 69, 70,
		71, 72, 74
	};
	o_nCount				= static_cast< int >( sizeof( s_aIndex ) / sizeof( s_aIndex[ 0 ] ) );
	return s_aIndex;
}

inline bool					IsKnownIndex( int i_nIndex )
{
	int						nCount = 0;
	const int *				pIndex = KnownIndexes( nCount );
	for( int i = 0; i < nCount; i++ )
	{
		if( pIndex[ i ] == i_nIndex )
		{
			return true;
		}
	}
	return false;
}

//
// The class pairs the client accepts. CNetwork::GetWeaponClass returns 255 for
// anything else, and a row with 255 is drawn in no tab at all.
//
inline bool					IsKnownClass2( const char * i_szClass2 )
{
	static const char *		s_aKnown[] = { "PW", "SW", "KN", "ET" };
	for( int i = 0; i < 4; i++ )
	{
		if( ( s_aKnown[ i ][ 0 ] | 0x20 ) == ( i_szClass2[ 0 ] | 0x20 ) &&
			( s_aKnown[ i ][ 1 ] | 0x20 ) == ( i_szClass2[ 1 ] | 0x20 ) &&
			i_szClass2[ 2 ] == '\0' )
		{
			return true;
		}
	}
	return false;
}

inline char					Upper( char c )
{
	return ( c >= 'a' && c <= 'z' ) ? static_cast< char >( c - 32 ) : c;
}

static Row					s_aRows[ s_nMaxRows ];
static int					s_nRowCount		= 0;
static int					s_nDropped		= 0;
static bool					s_bLoaded		= false;
// Experiment switch: with SA_SHOP_TEST_ANY=1 in the environment, a row may name
// any class1, any class2 and any item index, and it is sent as written. That is
// how the client's own tab rules get tested without guessing a value into the
// shipped catalogue. Unset, behaviour is exactly as before.
static bool					s_bAnyRow		= false;
static char					s_szLoadError[ s_nMaxErrorLen ] = { 0 };
static char					s_szErrors[ s_nMaxErrors ][ s_nMaxErrorLen ];
static int					s_nErrorCount	= 0;
static char					s_szPath[ 260 ]	= { 0 };

inline void					AddError( int i_nLine, const char * i_szWhy )
{
	if( s_nErrorCount >= s_nMaxErrors )
	{
		s_nDropped++;
		return;
	}
	sprintf( s_szErrors[ s_nErrorCount ], "line %d dropped: %s", i_nLine, i_szWhy );
	s_nErrorCount++;
	s_nDropped++;
}

inline bool					AlreadySold( int i_nIndex, int i_nPeriod )
{
	for( int i = 0; i < s_nRowCount; i++ )
	{
		if( s_aRows[ i ].nItemIndex == i_nIndex && s_aRows[ i ].nPeriod == i_nPeriod )
		{
			return true;
		}
	}
	return false;
}

inline bool					Load( const char * i_szPath )
{
	FILE *					pFile		= fopen( i_szPath, "rt" );

	const char *			szAny		= getenv( "SA_SHOP_TEST_ANY" );
	s_bAnyRow							= ( szAny != NULL && szAny[ 0 ] == '1' );

	s_nRowCount							= 0;
	s_nDropped							= 0;
	s_nErrorCount						= 0;
	s_bLoaded							= true;
	s_szLoadError[ 0 ]					= '\0';

	if( i_szPath != NULL )
	{
		strncpy( s_szPath, i_szPath, sizeof( s_szPath ) - 1 );
		s_szPath[ sizeof( s_szPath ) - 1 ] = '\0';
	}

	if( pFile == NULL )
	{
		sprintf( s_szLoadError, "cannot open %s", i_szPath ? i_szPath : "(null)" );
		return false;
	}

	char					szLine[ 512 ];
	int						nLine = 0;

	while( fgets( szLine, sizeof( szLine ), pFile ) != NULL )
	{
		nLine++;

		char *				p = szLine;
		while( *p == ' ' || *p == '\t' ) p++;

		if( *p == '\0' || *p == '\r' || *p == '\n' || *p == '#' || *p == ';' )
		{
			continue;
		}

		char *				pEnd = strpbrk( p, "\r\n" );
		if( pEnd != NULL )
		{
			*pEnd = '\0';
		}

		char				szWork[ 512 ];
		strncpy( szWork, p, sizeof( szWork ) - 1 );
		szWork[ sizeof( szWork ) - 1 ] = '\0';

		char *				pF[ 8 ] = { 0 };
		int					nFields = 0;
		char *				pTok = szWork;
		while( nFields < 8 && pTok != NULL )
		{
			pF[ nFields++ ]	= pTok;
			char * pBar		= strchr( pTok, '|' );
			if( pBar != NULL )
			{
				*pBar		= '\0';
				pTok		= pBar + 1;
			}
			else
			{
				pTok		= NULL;
			}
		}

		if( nFields < 8 )
		{
			AddError( nLine, "not 8 fields" );
			continue;
		}

		if( s_nRowCount >= s_nMaxRows )
		{
			AddError( nLine, "too many rows" );
			continue;
		}

		Row					stRow;
		memset( & stRow, 0, sizeof( stRow ) );

		char				cClass1 = pF[ 0 ][ 0 ];
		if( cClass1 >= 'A' && cClass1 <= 'Z' ) cClass1 = static_cast< char >( cClass1 + 32 );

		// Two families are sold: w = weapon, c = character. The client proved
		// both on its own screen - a w row lands in the weapon tabs, a c row
		// lands on the Character tab, and an i row lands nowhere (runs
		// 53071190242, 53071145279 and 53071151587). Anything else is refused.
		const bool			bCharacter	= ( cClass1 == 'c' );

		if( s_bAnyRow == false && cClass1 != 'w' && cClass1 != 'c' )
		{
			AddError( nLine, "class1 is not w or c (weapons and characters are sold)" );
			continue;
		}
		stRow.cClass1		= ( s_bAnyRow != false ) ? cClass1 : cClass1;

		if( s_bAnyRow == false && bCharacter == false && ( strlen( pF[ 1 ] ) != 2 || IsKnownClass2( pF[ 1 ] ) == false ) )
		{
			AddError( nLine, "class2 is not one of PW SW KN ET" );
			continue;
		}
		if( s_bAnyRow == false && bCharacter != false && strlen( pF[ 1 ] ) != 2 )
		{
			AddError( nLine, "character class2 is not two letters" );
			continue;
		}
		stRow.szClass2[ 0 ]	= Upper( pF[ 1 ][ 0 ] );
		stRow.szClass2[ 1 ]	= Upper( pF[ 1 ][ 1 ] );
		stRow.szClass2[ 2 ]	= '\0';

		stRow.nItemIndex	= atoi( pF[ 2 ] );
		// The weapon map is the client's WEAPONS.TXT index set. A character
		// index is a different space entirely, so it is not checked against it.
		if( s_bAnyRow == false && bCharacter == false && IsKnownIndex( stRow.nItemIndex ) == false )
		{
			AddError( nLine, "item index is not in the weapon map (sql/07_weapon_map.sql)" );
			continue;
		}

		stRow.bDefault		= ( pF[ 4 ][ 0 ] == 'Y' || pF[ 4 ][ 0 ] == 'y' );

		stRow.nPeriod		= atoi( pF[ 3 ] );
		// 0 is the only way this format can say "no period": a row that is
		// granted rather than sold and never expires. It is allowed only on a
		// default row, so a sale row still has to name a real period.
		const bool			bPermanent	= ( stRow.nPeriod == 0 && stRow.bDefault != false );
		if( bPermanent == false && ( stRow.nPeriod <= 0 || stRow.nPeriod > 365 ) )
		{
			AddError( nLine, "period is not between 1 and 365 days (0 only on a default row)" );
			continue;
		}
		stRow.bOnSale		= ( pF[ 5 ][ 0 ] == 'Y' || pF[ 5 ][ 0 ] == 'y' );
		stRow.nPrice		= atoi( pF[ 6 ] );
		stRow.nSort			= atoi( pF[ 7 ] );

		if( stRow.nPrice < 0 )
		{
			AddError( nLine, "negative price" );
			continue;
		}

		if( AlreadySold( stRow.nItemIndex, stRow.nPeriod ) )
		{
			AddError( nLine, "duplicate row: same item and period already in the list" );
			continue;
		}

		if( s_bAnyRow != false )
		{
			printf( "Shop test row line %d sent as written: class1=%c class2=%s index=%d period=%d price=%d\n",
					nLine, stRow.cClass1, stRow.szClass2, stRow.nItemIndex, stRow.nPeriod, stRow.nPrice );
			fflush( stdout );
		}

		s_aRows[ s_nRowCount++ ] = stRow;
	}

	fclose( pFile );

	if( s_nRowCount == 0 )
	{
		sprintf( s_szLoadError, "%s has no usable rows", i_szPath ? i_szPath : "(null)" );
		return false;
	}

	return true;
}

inline void					EnsureLoaded()
{
	if( s_bLoaded == false )
	{
		Load( "Shop.ini" );
	}
}

inline int					GetRowCount()
{
	return s_nRowCount;
}

inline const Row *			GetRow( int i_nIndex )
{
	if( i_nIndex < 0 || i_nIndex >= s_nRowCount )
	{
		return NULL;
	}
	return & s_aRows[ i_nIndex ];
}

inline int					GetDroppedCount()
{
	return s_nDropped;
}

inline int					GetErrorCount()
{
	return s_nErrorCount;
}

inline const char *			GetError( int i_nIndex )
{
	if( i_nIndex < 0 || i_nIndex >= s_nErrorCount )
	{
		return NULL;
	}
	return s_szErrors[ i_nIndex ];
}

inline const char *			GetLoadError()
{
	return s_szLoadError;
}

inline const char *			GetPath()
{
	return s_szPath;
}

} /* ShopList */
