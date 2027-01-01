#pragma once

//
// Friend registry helpers.
//
// The rows the stored procedures return are the same shape the clan side uses:
// one row per line, fields separated by '|', rows separated by CR. Nothing here
// touches the database or the network, so it can be tested on its own.
//

#include <string.h>
#include <stdio.h>

namespace GameServer {		namespace Buddy {

enum						{
	//
	// server policy, not a client number: the client only knows the text
	// "You can't add any more Buddies" (CShell.dll 0x1027e250) and never
	// states a limit.
	//
	s_nMaxFriends		= 50,
	s_nNameLen			= 44,
	s_nUserNoLen		= 20,
};

struct Friend
{
	char					szUserNo[ s_nUserNoLen ];
	char					szNick[ s_nNameLen ];
};

inline void
CopyField( char * o_strDst, const char * i_strSrc, int i_nCap )
{
	int						i		= 0;

	if( i_strSrc == NULL )	{ o_strDst[ 0 ] = '\0'; return; }
	for( ; i < i_nCap - 1 && i_strSrc[ i ] != '\0'; i++ )
	{
		o_strDst[ i ]			= i_strSrc[ i ];
	}
	o_strDst[ i ]				= '\0';
}

//
// Parse "userNo|nick" rows. Returns the number of rows copied.
//
inline int
ParseRows( const char * i_pRows, Friend * o_pOut, int i_nMax )
{
	int						nCount	= 0;
	const char *			p		= i_pRows;

	if( i_pRows == NULL )	return 0;

	while( p != NULL && *p != '\0' && nCount < i_nMax )
	{
		const char *		pEnd	= strchr( p, '\r' );
		int					nLen	= ( pEnd != NULL ) ? (int)( pEnd - p ) : (int)strlen( p );
		int					nCopy	= ( nLen < 400 ) ? nLen : 400;
		char				szRow[ 401 ];
		int					i;

		for( i = 0; i < nCopy; i++ )	szRow[ i ] = p[ i ];
		szRow[ i ]				= '\0';

		char *				pBar	= strchr( szRow, '|' );
		if( pBar != NULL )
		{
			*pBar				= '\0';
			CopyField( o_pOut[ nCount ].szUserNo, szRow, s_nUserNoLen );
			CopyField( o_pOut[ nCount ].szNick, pBar + 1, s_nNameLen );
			nCount++;
		}

		p						= ( pEnd != NULL ) ? pEnd + 1 : NULL;
	}

	return nCount;
}

//
// The codes the lobby's OnResponse switches on. Kept here rather than in
// GameServer/Query.h so the buddy change is one file to read; the values must
// not collide with the clan ones, so they sit high.
//
struct E_QUERY {			enum ENUM {
	REQ_LIST				= 9101,
	REQ_WATCH				= 9102,
	REQ_ADD					= 9103,
	REQ_ACCEPT				= 9104,
	REQ_DEL					= 9105,
}; /* ENUM */				}; /* E_QUERY */

} /* Buddy */
} /* GameServer */
