#include "StdAfx.h"

#include "./OnItem.h"

#include <time.h>
#include <stdlib.h>

#include "../IPlayer.h"
#include "../ICaster.h"
#include "../Query.h"
#include "../Player/Memento.h"
#include "../Player/State/Login/ShopList.h"

#include "../../../Share/Packet/Builder.h"
#include "../../../Share/Packet/Service/Item.h"

#include "../../Dispatcher/IConsole.h"
#include "../../Dispatcher/ITime.h"

namespace GameServer {		namespace NoneResponser {

OnItem::OnItem()
{
}

OnItem::~OnItem()
{
}

// ---------------------------------------------------------------------------
//  Reads @o_sp_rtn and, when it is 0, the rows. Same shape as
//  NoneResponser::OnClan::readRows: the raw string is copied into a buffer of
//  our own before it is parsed, because STRING is short and an inventory is
//  longer than one row.
// ---------------------------------------------------------------------------
int
OnItem::readRows( IQUERY * i_pQuery, const char * i_strSp, char * o_szRows, size_t i_nSize )
{
	INT nResult				= -99;

	if( o_szRows == NULL || i_nSize == 0 )
	{
		return -99;
	}
	o_szRows[ 0 ]			= 0;

	try
	{
		nResult				= IQUERY::IRESPONSER()->ReadInt( i_pQuery, STRING( "@o_sp_rtn" ) );
		if( nResult == 0 )
		{
			const char * pRows = IQUERY::IRESPONSER()->ReadRawString( i_pQuery, STRING( "@o_result_str" ) );
			if( pRows != NULL )
			{
				strncpy_s( o_szRows, i_nSize, pRows, i_nSize - 1 );
			}
		}
	}
	catch( _com_error & e )
	{
		::_bstr_t clsSource( e.Source() );
		::_bstr_t clsDetail( e.Description() );

		STRING strSource;
		STRING strDetail;
		strSource.Printf( "Dev\t[RESP_ERR] Source: %s\r\n", static_cast< CHAR * >( clsSource ) );
		strDetail.Printf( "Dev\t[RESP_ERR] Detail: %s\r\n", static_cast< CHAR * >( clsDetail ) );

		::Dispatcher::ICONSOLE()->Write( strSource );
		::Dispatcher::ICONSOLE()->Write( strDetail );

		nResult				= -99;
	}
	catch( ... )
	{
		nResult				= -99;
	}

	if( i_pQuery->GetResult() == IQUERY::E_RESULT::FAIL )
	{
		nResult				= -99;
	}

	String< 1024 > strDbLog;
	strDbLog.Printf( "DB\t%s\t%s\t%d\t%s",
							::Dispatcher::ITIME()->GetTime().GetCSTR(),
							i_strSp != NULL ? i_strSp : "SP_GS_ITEM_OWNED_R",
							nResult,
							i_pQuery->GetLog().GetCSTR() );
	::Dispatcher::ICONSOLE()->WriteUnsafe( strDbLog.GetCSTR() );

	return nResult;
}

int
OnItem::splitRow( char * i_pRow, char ** o_apField, int i_nMax )
{
	int						nField = 0;
	char *					p = i_pRow;

	if( i_pRow == NULL || o_apField == NULL || i_nMax <= 0 )
	{
		return 0;
	}

	o_apField[ nField++ ]	= p;

	while( * p != 0 && nField < i_nMax )
	{
		if( * p == '|' )
		{
			* p			= 0;
			o_apField[ nField++ ] = p + 1;
		}
		p++;
	}

	return nField;
}

// ---------------------------------------------------------------------------
//  Counts the rows, sends 705 with that count and the server's date, then one
//  706 per row whose code the catalogue holds. A row whose index is not in the
//  catalogue is counted but not sent: the client would drop it anyway, and
//  saying so in the log is better than a silent gap.
// ---------------------------------------------------------------------------
void
OnItem::castInventory( IPlayer * i_pPlayer, const char * i_szRows )
{
	namespace				I = ::Packet::Service::Item;

	if( i_pPlayer == NULL )
	{
		return;
	}

	char					szWork[ 8000 ];
	strncpy_s( szWork, sizeof( szWork ), i_szRows != NULL ? i_szRows : "", sizeof( szWork ) - 1 );
	szWork[ sizeof( szWork ) - 1 ] = 0;

	int						nRows = 0;
	for( const char * p = szWork; * p != 0; )
	{
		const char *		pEnd = p;
		while( * pEnd != 0 && * pEnd != '\r' && * pEnd != '\n' ) pEnd++;
		if( pEnd != p )
		{
			nRows++;
		}
		while( * pEnd == '\r' || * pEnd == '\n' ) pEnd++;
		p					= pEnd;
	}

	// 705. The client logs the count and the date and sets its dump directory
	// from them; it does not compare the count with the rows that follow, so a
	// wrong count cannot hide the list the way a wrong 587 count hides the shop.
	I::SN_Inven *			pInven = ::Packet::Builder::Build< I::SN_Inven >();
	pInven->m_nCount		= static_cast< short >( nRows );

	::time_t				tNow = ::time( NULL );
	::tm *					pTm = ::localtime( & tNow );
	if( pTm != NULL )
	{
		const int			nYear = pTm->tm_year + 1900;
		pInven->m_byYear	= static_cast< unsigned char >( nYear >= 2000 ? nYear - 2000 : 0 );
		pInven->m_byMonth	= static_cast< unsigned char >( pTm->tm_mon + 1 );
		pInven->m_byDay		= static_cast< unsigned char >( pTm->tm_mday );
		pInven->m_byHour	= static_cast< unsigned char >( pTm->tm_hour );
		pInven->m_byMinute	= static_cast< unsigned char >( pTm->tm_min );
	}
	pInven->m_byPad0B		= 0;

	ICASTER()->Cast( i_pPlayer, pInven );

	// One 706 per row.
	ShopList::EnsureLoaded();

	int						nSent = 0;
	int						nSkip = 0;

	char *					p = szWork;
	while( * p != 0 )
	{
		char *				pEnd = p;
		while( * pEnd != 0 && * pEnd != '\r' && * pEnd != '\n' ) pEnd++;

		const char			cSaved = * pEnd;
		* pEnd				= 0;

		if( * p != 0 )
		{
			char *			apField[ 8 ] = { 0 };
			const int		nField = splitRow( p, apField, 8 );

			if( nField >= 3 && apField[ 2 ] != NULL && strlen( apField[ 2 ] ) >= 16 )
			{
				const int	nIndex = atoi( apField[ 0 ] );

				const ShopList::Row * pRow = NULL;
				for( int i = 0; i < ShopList::GetRowCount(); i++ )
				{
					const ShopList::Row * pFound = ShopList::GetRow( i );
					if( pFound != NULL && pFound->nItemIndex == nIndex )
					{
						pRow	= pFound;
						break;
					}
				}

				if( pRow != NULL )
				{
					I::SN_Item * pItem = ::Packet::Builder::Build< I::SN_Item >();

					pItem->m_cClass1		= ShopList::Upper( pRow->cClass1 );
					pItem->m_stClass2[ 0 ]	= pRow->szClass2[ 0 ];
					pItem->m_stClass2[ 1 ]	= pRow->szClass2[ 1 ];
					pItem->m_byPad7			= 0;
					pItem->m_nCode			= static_cast< unsigned short >( nIndex );

					// expire_time comes back as YYYY-MM-DD HH:MM:SS.
					const char * szExpire	= apField[ 2 ];
					const int	nExpYear	= atoi( szExpire );

					pItem->m_byYear			= static_cast< unsigned char >( nExpYear >= 2000 ? nExpYear - 2000 : 0 );
					pItem->m_byMonth		= static_cast< unsigned char >( atoi( szExpire + 5 ) );
					pItem->m_byDay			= static_cast< unsigned char >( atoi( szExpire + 8 ) );
					pItem->m_byHour			= static_cast< unsigned char >( atoi( szExpire + 11 ) );

					ICASTER()->Cast( i_pPlayer, pItem );
					nSent++;
				}
				else
				{
					nSkip++;
				}
			}
			else
			{
				nSkip++;
			}
		}

		* pEnd				= cSaved;
		p					= pEnd;
		while( * p == '\r' || * p == '\n' ) p++;
	}

	STRING					strLog;
	strLog.Printf( "Inventory\tsend rows=%d sent=%d skipped=%d (a skipped row is one the catalogue does not hold)\r\n",
				   nRows, nSent, nSkip );
	::Dispatcher::ICONSOLE()->Write( strLog );
}

void
OnItem::OnOwned( IQUERY * i_pQuery )
{
	typedef					Query::Result
							RESULT;

	Assert( i_pQuery->GetCode() == RESULT::E_CODE::REQ_ITEM_OWNED_READ );

	IPlayer::IContainer::USERNO strUserNo;
	char					szRows[ 8000 ];

	const int				nResult = readRows( i_pQuery, "SP_GS_ITEM_OWNED_R", szRows, sizeof( szRows ) );

	try
	{
		strUserNo			= IPlayer::IContainer::USERNO( IQUERY::IRESPONSER()->ReadString( i_pQuery, STRING( "@i_user_no" ) ).GetCSTR() );
	}
	catch( ... )
	{
	}

	IPlayer *				pPlayer = IPlayer::ICONTAINER()->FindUserNo( strUserNo );

	if( pPlayer == NULL )
	{
		return;
	}

	// A failed read sends nothing: an empty 705 would tell the client the
	// inventory is empty, which is a claim the database did not make.
	if( nResult != 0 )
	{
		STRING				strLog;
		strLog.Printf( "Inventory\tread user=%s rtn=%d - nothing sent\r\n",
					   strUserNo.GetCSTR(), nResult );
		::Dispatcher::ICONSOLE()->Write( strLog );
		return;
	}

	castInventory( pPlayer, szRows );
}

} /* NoneResponser */		} /* GameServer */
