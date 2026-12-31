#pragma once

// ===========================================================================
//  Player/Achievement/Cast.h - send the four achievement blocks.
//
//  The four packets are fixed-length and carry no count and no ids: the
//  position is the achievement. They are filled from the player's stock,
//  which holds the 21 values in exactly this order.
//  See docs/04-achievements.md and Share/Packet/Service/Achievement.h.
//
//  Each packet is built, filled and cast before the next is built: the
//  builder hands back one shared buffer, so building two packets before
//  casting either would overwrite the first.
// ===========================================================================

#include "../../ICaster.h"
#include "../../IPlayer.h"
#include "../Memento.h"
#include "../../../Share/Packet/Builder.h"
#include "../../../Share/Packet/Service/Achievement.h"
#include "../../../Dispatcher/IConsole.h"

namespace GameServer {		namespace Player {			namespace Achievement {

// A value the client shows is an unsigned count: its setters turn anything
// negative into zero. Clamping here keeps the packet honest even if a value
// ever arrives from somewhere that did not clamp.
static inline int
clamp( CINT i_nValue )
{
	return ( i_nValue < 0 ) ? 0 : i_nValue;
}

static inline void
Cast( IPlayer * i_pPlayer )
{
	namespace				A = ::Packet::Service::Achievement;
	typedef					::LogicObject::Player::Stock
							STOCK;

	if( i_pPlayer == NULL )
	{
		return;
	}

	STOCK &					stStock = i_pPlayer->GetMemento()->GetStock();

	// 661: ordinals 0..5, the six weapon categories.
	A::SN_WeaponKills * pWeapon	= ::Packet::Builder::Build<A::SN_WeaponKills>();
	for( int i = 0; i < 6; i++ )
	{
		pWeapon->m_nValue[ i ]	= clamp( stStock.m_nAch[ i ] );
	}
	ICASTER()->Cast( i_pPlayer, pWeapon );

	// 662: ordinals 6..9, the four mission counts.
	A::SN_MissionCounts * pMission	= ::Packet::Builder::Build<A::SN_MissionCounts>();
	for( int i = 0; i < 4; i++ )
	{
		pMission->m_nValue[ i ]	= clamp( stStock.m_nAch[ 6 + i ] );
	}
	ICASTER()->Cast( i_pPlayer, pMission );

	// 663: ordinals 10..15, the six modes.
	A::SN_ModeWins * pMode	= ::Packet::Builder::Build<A::SN_ModeWins>();
	for( int i = 0; i < 6; i++ )
	{
		pMode->m_nValue[ i ]	= clamp( stStock.m_nAch[ 10 + i ] );
	}
	ICASTER()->Cast( i_pPlayer, pMode );

	// 664: ordinals 16..20, the five social counts.
	A::SN_SocialCounts * pSocial	= ::Packet::Builder::Build<A::SN_SocialCounts>();
	for( int i = 0; i < 5; i++ )
	{
		pSocial->m_nValue[ i ]	= clamp( stStock.m_nAch[ 16 + i ] );
	}
	ICASTER()->Cast( i_pPlayer, pSocial );

	// One line per send, so a run can see that the four blocks went out and
	// what they carried: a wrong read then shows in the log, not only on the
	// screen. Same numbers, same order as the packets.
	String< 512 > strSent;
	strSent.Printf( "Dev\tAch 661-664 -> U(%d): %d %d %d %d %d %d | %d %d %d %d | %d %d %d %d %d %d | %d %d %d %d %d\r\n",
					i_pPlayer->GetIndex(),
					clamp( stStock.m_nAch[  0 ] ), clamp( stStock.m_nAch[  1 ] ), clamp( stStock.m_nAch[  2 ] ),
					clamp( stStock.m_nAch[  3 ] ), clamp( stStock.m_nAch[  4 ] ), clamp( stStock.m_nAch[  5 ] ),
					clamp( stStock.m_nAch[  6 ] ), clamp( stStock.m_nAch[  7 ] ), clamp( stStock.m_nAch[  8 ] ),
					clamp( stStock.m_nAch[  9 ] ),
					clamp( stStock.m_nAch[ 10 ] ), clamp( stStock.m_nAch[ 11 ] ), clamp( stStock.m_nAch[ 12 ] ),
					clamp( stStock.m_nAch[ 13 ] ), clamp( stStock.m_nAch[ 14 ] ), clamp( stStock.m_nAch[ 15 ] ),
					clamp( stStock.m_nAch[ 16 ] ), clamp( stStock.m_nAch[ 17 ] ), clamp( stStock.m_nAch[ 18 ] ),
					clamp( stStock.m_nAch[ 19 ] ), clamp( stStock.m_nAch[ 20 ] ) );
	::Dispatcher::ICONSOLE()->WriteUnsafe( strSent.GetCSTR() );
}

} /* Achievement */	} /* Player */		} /* GameServer */
