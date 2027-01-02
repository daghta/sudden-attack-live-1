#pragma once

#include "../INoneResponser.h"
#include "../IPlayer.h"

namespace GameServer {		namespace NoneResponser {

// ---------------------------------------------------------------------------
//  The owned items, read from the database.
//
//  sql/19_item_owned.sql, SP_GS_ITEM_OWNED_R, answers one row per owned
//  item+period: item_index | period_days | expire_time (YYYY-MM-DD HH:MM:SS),
//  fields separated by '|' and rows by CR.
//
//  The client is fed with 705 (SN_Inven: the count and the server's own date)
//  and then one 706 (SN_Item) per row, in that order. Both are read from
//  SAREVO/game/CShell.dll, md5 5467eece716992ec2b609c45b88ea035: 705 handler
//  0x10159ed6, 706 handler 0x10159fb5, and both end in CNetwork::AddInvenItem
//  (0x1014dec0), which resolves the code against the shop catalogue the client
//  was already sent. That is why this read is asked for after the catalogue's
//  589 and not at login.
//
//  item_index in the table is the client's own WEAPONS.TXT section number, the
//  same value the 588 record carries at +8, so no mapping is needed here; the
//  class pair is the one thing taken from the catalogue row.
// ---------------------------------------------------------------------------
class OnItem
{
public:
	typedef					::Dispatcher::IQuery
							IQUERY;

public:
							OnItem();
	virtual					~OnItem();

	// REQ_ITEM_OWNED_READ  SP_GS_ITEM_OWNED_R  the inventory, as 705 + 706 rows
	static void				OnOwned( IQUERY * i_pQuery );

private:
	static int				readRows( IQUERY * i_pQuery, const char * i_strSp, char * o_szRows, size_t i_nSize );
	static int				splitRow( char * i_pRow, char ** o_apField, int i_nMax );
	static void				castInventory( IPlayer * i_pPlayer, const char * i_szRows );
};

} /* NoneResponser */		} /* GameServer */
