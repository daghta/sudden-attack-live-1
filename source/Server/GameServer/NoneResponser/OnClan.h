#pragma once

#include "../INoneResponser.h"
#include "../IPlayer.h"

namespace GameServer {		namespace NoneResponser {

// ---------------------------------------------------------------------------
//  The clan store's persistence. One handler per stored procedure in
//  sql/18_clan.sql, and one query code per handler in GameServer/Query.h.
//
//  Rows come back the way the procedures build them: fields separated by '|',
//  rows separated by CR (CHAR(13)). They are split in readRows and splitRow,
//  the same way NoneResponser::OnAchievement splits its rows, and a row that
//  does not have the fields it should is dropped instead of read past its end.
//
//  The reads fill the store and then send the page through
//  Player/Clan/Cast.h, so a page opened on an empty store is drawn from the
//  database rather than staying blank. The writes are the database's; the
//  handlers here only read their result back.
// ---------------------------------------------------------------------------
class OnClan
{
public:
	typedef					::Dispatcher::IQuery
							IQUERY;

public:
							OnClan();
	virtual					~OnClan();

	// REQ_CLAN_INFO_READ   SP_GS_CLAN_INFO_R   the clan row, then the members
	// REQ_CLAN_MEMBER_READ SP_GS_CLAN_MEMBER_R one row per member
	static void				OnInfo( IQUERY * i_pQuery );
	static void				OnMember( IQUERY * i_pQuery );

	// REQ_CLAN_CREATE      SP_GS_CLAN_C        the clan number it took
	// REQ_CLAN_JOIN        SP_GS_CLAN_JOIN     the clan number it joined
	static void				OnCreate( IQUERY * i_pQuery );
	static void				OnJoin( IQUERY * i_pQuery );

	// The writes whose answer is only a return code.
	static void				OnLeave( IQUERY * i_pQuery );
	static void				OnKick( IQUERY * i_pQuery );
	static void				OnMark( IQUERY * i_pQuery );
	static void				OnName( IQUERY * i_pQuery );

	// REQ_CLAN_SEARCH      SP_GS_CLAN_SEARCH_R one row, sent as 585
	static void				OnSearch( IQUERY * i_pQuery );

private:
	static int				readRows( IQUERY * i_pQuery, const char * i_strSp, char * o_szRows, size_t i_nSize );
	static int				splitRow( char * i_pRow, char ** o_apField, int i_nMax );
	static void				requestMembers( IQUERY * i_pQuery, const char * i_strUserNo, IPlayer * i_pPlayer );
};

} /* NoneResponser */		} /* GameServer */
