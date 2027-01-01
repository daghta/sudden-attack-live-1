#pragma once

//
// Who has this player as a friend.
//
// The client only ever reads a friend's status from a record the server sends
// (see Buddy.h), so a player who quits has to be announced to everyone who
// keeps him in their list. That list is known when the player comes online, in
// the answer to SP_GS_BUDDY_WATCH_R, and it is kept here so the logout path
// needs no database round trip: a query started while the session is being
// torn down has no state left to answer into.
//
// Fixed arrays, the same way ClanMgr.h keeps its registry. Only Lobby.cpp
// touches this table, so the static storage has one copy in practice.
//

#include "BuddyMgr.h"

namespace GameServer {		namespace Buddy {

enum						{ s_nMaxWatchers = 1024 };

struct Watcher
{
	char					szFriend[ s_nUserNoLen ];
	char					szOwner[ s_nUserNoLen ];
	char					szNick[ s_nNameLen ];
};

static Watcher				s_stWatchers[ s_nMaxWatchers ];
static int					s_nWatcherCount = 0;

inline void
ClearWatchers( const char * i_strFriend )
{
	int						i		= 0;

	while( i < s_nWatcherCount )
	{
		if( strcmp( s_stWatchers[ i ].szFriend, i_strFriend ) == 0 )
		{
			s_stWatchers[ i ]	= s_stWatchers[ s_nWatcherCount - 1 ];
			s_nWatcherCount--;
		}
		else
		{
			i++;
		}
	}
}

inline void
SetWatchers( const char * i_strFriend, const char * i_pRows )
{
	Friend					stList[ s_nMaxFriends ];
	int						nCount;
	int						i;

	ClearWatchers( i_strFriend );

	nCount					= ParseRows( i_pRows, stList, s_nMaxFriends );

	for( i = 0; i < nCount && s_nWatcherCount < s_nMaxWatchers; i++ )
	{
		Watcher &			stRow	= s_stWatchers[ s_nWatcherCount++ ];

		CopyField( stRow.szFriend, i_strFriend, s_nUserNoLen );
		CopyField( stRow.szOwner, stList[ i ].szUserNo, s_nUserNoLen );
		CopyField( stRow.szNick, stList[ i ].szNick, s_nNameLen );
	}
}

inline int
GetWatchers( const char * i_strFriend, Watcher * o_pOut, int i_nMax )
{
	int						nCount	= 0;
	int						i;

	for( i = 0; i < s_nWatcherCount && nCount < i_nMax; i++ )
	{
		if( strcmp( s_stWatchers[ i ].szFriend, i_strFriend ) == 0 )
		{
			o_pOut[ nCount++ ]	= s_stWatchers[ i ];
		}
	}

	return nCount;
}

} /* Buddy */
} /* GameServer */
