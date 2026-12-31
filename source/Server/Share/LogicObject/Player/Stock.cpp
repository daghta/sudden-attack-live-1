#include "StdAfx.h"

#include "./Stock.h"

namespace LogicObject {		namespace Player {

Stock::Stock()
{
	m_strNick[ 0 ]			= '\0';
	m_byGrade				= 0;

	for( int i = 0; i < s_nAchCount; i++ )
	{
		m_nAch[ i ]			= 0;
	}
	m_bAchLoaded			= false;
}

void
Stock::SetNick( const char * i_strNick )
{
	for( int i = 0; i < TYPE::s_nUserNick; i++ )
	{
		m_strNick[ i ]		= i_strNick[ i ];
		if( m_strNick[ i ] == '\0' )
		{
			break;
		}
	}
	m_strNick[ TYPE::s_nUserNick - 1 ] = '\0';
}

const char *
Stock::GetNick() const
{
	return m_strNick;
}

} /* Player */				} /* LogicObject */