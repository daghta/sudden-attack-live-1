#pragma once

// ===========================================================================
//  Player/Clan/Cast.h - the two clan packets the server builds from the store.
//
//  540 SN_ClanInfo is the clan itself, followed by one 541 SN_ClanMember per
//  member in stored order, the owner first. The client's page is empty until
//  540 arrives (its handler 0x10156e2f only writes the packet's fields into the
//  page), so this is the one place the page is built, and both the handlers in
//  Lobby and the database answer in NoneResponser::OnClan call it.
//
//  585 SN_ClanSearchResult is the search answer. Its shape is the client's,
//  read at 0x10156823: result byte, then the numbers and names the client
//  passes to its own search dialog.
//
//  The builder hands back one shared buffer, so each packet is built, filled
//  and cast before the next is built.
// ===========================================================================

#include "../../ICaster.h"
#include "../../IPlayer.h"
#include "../Memento.h"
#include "../../Clan.h"
#include "../../../Share/Packet/Builder.h"
#include "../../../Share/Packet/Service/Clan.h"
#include "../../../Dispatcher/IConsole.h"

namespace GameServer {		namespace Player {			namespace Clan {

// Copies a name into a packet field, always terminated.
static inline void
copyText( char * i_strDst, size_t i_nSize, const char * i_strSrc )
{
	if( i_strDst == NULL || i_nSize == 0 )
	{
		return;
	}
	size_t i				= 0;
	if( i_strSrc != NULL )
	{
		for( ; i + 1 < i_nSize && i_strSrc[i] != 0; ++i )
		{
			i_strDst[i]		= i_strSrc[i];
		}
	}
	i_strDst[i]				= 0;
}

// The builder hands back one shared buffer, so a body is cleared before it is
// filled. The header the builder just wrote is left alone.
static inline void
clearBody( void * i_pPacket, size_t i_nSize )
{
	memset( reinterpret_cast< char * >( i_pPacket ) + sizeof( CPacket ), 0, i_nSize - sizeof( CPacket ) );
}

// 540, then one 541 per member. A player with no clan still gets the 540, with
// an empty name and no members: that is what the page draws as "Not in Clan",
// and a page that opens empty is better than a page that never opens.
static inline void
CastPage( IPlayer * i_pPlayer )
{
	namespace				CL = ::Packet::Service::Clan;

	if( i_pPlayer == NULL )
	{
		return;
	}
	Memento * pMemento		= i_pPlayer->GetMemento();
	if( pMemento == NULL )
	{
		return;
	}

	::GameServer::Clan::RECORD * pClan = ::GameServer::Clan::REGISTRY()->FindByUser( std::string( pMemento->GetUserNo().GetCSTR() ) );

	CL::SN_ClanInfo * pInfo = ::Packet::Builder::Build< CL::SN_ClanInfo >();
	clearBody( pInfo, sizeof( CL::SN_ClanInfo ) );
	if( pClan != NULL )
	{
		copyText( pInfo->m_szClan, sizeof( pInfo->m_szClan ), pClan->strName.c_str() );
		copyText( pInfo->m_szOwner, sizeof( pInfo->m_szOwner ), pClan->strOwner.c_str() );
		copyText( pInfo->m_szMsg, sizeof( pInfo->m_szMsg ), pClan->strMsg.c_str() );
		pInfo->m_dwMembers		= static_cast< unsigned int >( pClan->members.size() );
		pInfo->m_dwWin			= pClan->dwWin;
		pInfo->m_dwLose			= pClan->dwLose;
		pInfo->m_dwOwnerGrade	= 0;
		pInfo->m_dwEmblemBack	= pClan->dwEmblemBack;
		pInfo->m_dwEmblem		= pClan->dwEmblem;
		pInfo->m_dwEmblemBackId	= pClan->dwEmblemBackId;
		pInfo->m_dwEmblemId		= pClan->dwEmblemId;
	}
	ICASTER()->Cast( i_pPlayer, pInfo );

	if( pClan == NULL )
	{
		return;
	}

	for( size_t i = 0; i < pClan->members.size(); ++i )
	{
		CL::SN_ClanMember * pRow = ::Packet::Builder::Build< CL::SN_ClanMember >();
		clearBody( pRow, sizeof( CL::SN_ClanMember ) );
		copyText( pRow->m_szNick, sizeof( pRow->m_szNick ), pClan->members[i].strNick.c_str() );
		pRow->m_dwGrade			= pClan->members[i].dwGrade;
		pRow->m_dwWin			= pClan->members[i].dwWin;
		pRow->m_dwLose			= pClan->members[i].dwLose;
		pRow->m_dwIndex			= static_cast< unsigned int >( i );
		pRow->m_byConnected		= 1;
		ICASTER()->Cast( i_pPlayer, pRow );
	}
}

// 585, the answer to a search. The client reads the result byte at +4, then
// the clan name at +0x2c, the dwords at +8, +0xc and +0x10, the master nick at
// +0x41 and the dwords at +0x14 to +0x28 (0x101568a4-0x101568c7).
static inline void
CastSearchResult( IPlayer * i_pPlayer, const ::GameServer::Clan::RECORD * i_pClan, unsigned int i_dwMembers )
{
	namespace				CL = ::Packet::Service::Clan;

	if( i_pPlayer == NULL )
	{
		return;
	}

	CL::SN_ClanSearchResult * pAck = ::Packet::Builder::Build< CL::SN_ClanSearchResult >();
	clearBody( pAck, sizeof( CL::SN_ClanSearchResult ) );
	if( i_pClan == NULL )
	{
		pAck->m_byResult		= 1;		// "Clan not found."
	}
	else
	{
		pAck->m_byResult		= 0;
		pAck->m_dwClanNo		= i_pClan->dwId;
		pAck->m_dwMembers		= i_dwMembers;
		pAck->m_dwWin			= i_pClan->dwWin;
		pAck->m_dwLose			= i_pClan->dwLose;
		copyText( pAck->m_szClan, sizeof( pAck->m_szClan ), i_pClan->strName.c_str() );
		copyText( pAck->m_szMaster, sizeof( pAck->m_szMaster ), i_pClan->strOwner.c_str() );
	}
	ICASTER()->Cast( i_pPlayer, pAck );
}

} /* Clan */				} /* Player */				} /* GameServer */
