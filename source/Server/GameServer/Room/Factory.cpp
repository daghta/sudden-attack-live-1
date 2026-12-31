#include "StdAfx.h"

#include "./Factory.h"
#include "../../Dispatcher/IConsole.h"

namespace GameServer {		namespace Room {

Factory::Factory()
{
	m_pPool					= new POOL;

	m_pProcess				= new Process::Provider();

	for( INT i = 0; i < OPTION::E_MODE::__MAX__; i++ )
	{
		m_stSpectators[ i ]	= -1;
	}

	this->install();
}

Factory::~Factory()
{
	this->uninstall();

	SAFE_DELETE( m_pProcess );

	SAFE_DELETE( m_pPool );
}

IRoom *
Factory::Create( IChannel * i_pChannel, IPlayer * i_pPlayer, CNAME & i_strName, CPASS & i_strPass, COPTION & i_stOption )
{
	Provider * pProvider	= m_pPool->Capture();
	pProvider->Capture( i_pChannel, i_pPlayer, i_strName, i_strPass, i_stOption );

	return pProvider;
}

IRoom *
Factory::Create( IChannel * i_pChannel )
{
	Provider * pProvider	= m_pPool->Capture();
	pProvider->Capture( i_pChannel );

	return pProvider;
}

void
Factory::Destroy( IRoom * i_pRoom )
{
	Provider * pProvider	= static_cast<Provider *>( i_pRoom );
	
	pProvider->Release();
	m_pPool->Release( pProvider );
}

void
Factory::SetSpectatorTime( OPTION::E_MODE::ENUM i_eMode, CINT i_nSec )
{
	ASSERT( i_nSec >= 0 );
	ASSERT( m_stSpectators[ i_eMode ] < 0 );
	
	m_stSpectators[ i_eMode ]	= i_nSec;
}

CINT
Factory::GetSpectatorTime( OPTION::E_MODE::ENUM i_eMode )
{
	INT nMode				= static_cast<INT>( i_eMode );

	// The array is sized to E_MODE::__MAX__ and only RESPAWN and BOMB are ever
	// filled (GameServer.cpp:189-190). Any other mode the client can now create
	// would read past the member, so the index is checked rather than asserted -
	// Assert is an INT 3 too, and the mode is a number the client chose.
	//
	// A mode with no time loaded returns 0x7fffffff so that the only caller
	// (Room/Provider.cpp:410, "nSecDiff > GetSpectatorTime( mode )") can never
	// be true: a missing rule must not turn a readying player into a spectator.
	if( nMode < 0 || nMode >= static_cast<INT>( OPTION::E_MODE::__MAX__ ) )
	{
		STRING strLog;
		strLog.Printf( "Factory : GetSpectatorTime : mode %d is outside the spectator table, returning 0x7fffffff (never a spectator)\r\n", nMode );
		::Dispatcher::ICONSOLE()->Output( strLog );
		return 0x7fffffff;
	}

	if( m_stSpectators[ nMode ] < 0 )
	{
		STRING strLog;
		strLog.Printf( "Factory : GetSpectatorTime : mode %d has no spectator time loaded, returning 0x7fffffff (never a spectator)\r\n", nMode );
		::Dispatcher::ICONSOLE()->Output( strLog );
		return 0x7fffffff;
	}

	return m_stSpectators[ nMode ];
}

} /* Room */				} /* GameServer */