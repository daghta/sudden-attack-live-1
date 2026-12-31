// ===========================================================================
//  source/Server/GameServer/Clan.h  -  the server's clan store.
//
//  This file holds the records only. The packets that read and write them are
//  in Player/State/Login/Lobby.cpp, which is the state a player is in while the
//  clan page is open, and the packet layouts are in
//  Share/Packet/Service/Clan.h.
//
//  The store is in memory for this build. sql/18_clan.sql holds the tables and
//  procedures the same records are meant to be read from and written to, and
//  the note at the top of that file says what is and is not wired yet.
// ===========================================================================
#pragma once

#include <map>
#include <string>
#include <vector>

namespace GameServer {		namespace Clan {

// ---------------------------------------------------------------------------
//  One member. dwGrade is the grade the clan page draws in the grade column:
//  0 is the owner, 1 to 4 the lower grades. The client's own messages talk
//  about an owner and about promoting and kicking, so the numbers are only
//  ever compared, never printed.
// ---------------------------------------------------------------------------
struct MEMBER
{
	std::string				strUserNo;
	std::string				strNick;
	unsigned int			dwGrade;
	unsigned int			dwWin;
	unsigned int			dwLose;
};

// ---------------------------------------------------------------------------
//  One clan. The four emblem fields are the ones 540 carries; the client never
//  says what they mean beyond drawing them, and 648 sends the same four back.
// ---------------------------------------------------------------------------
struct RECORD
{
	unsigned int			dwId;
	std::string				strName;
	std::string				strOwnerUserNo;
	std::string				strOwner;
	std::string				strMsg;
	unsigned int			dwWin;
	unsigned int			dwLose;
	unsigned int			dwEmblemBack;
	unsigned int			dwEmblem;
	unsigned int			dwEmblemBackId;
	unsigned int			dwEmblemId;
	std::vector<MEMBER>		members;

	MEMBER *				FindMember( const std::string & strUserNo )
	{
		for( size_t i = 0; i < members.size(); ++i )
		{
			if( members[i].strUserNo == strUserNo )
			{
				return & members[i];
			}
		}
		return NULL;
	}
};

// ---------------------------------------------------------------------------
//  The store. One process-wide instance, found through REGISTRY().
// ---------------------------------------------------------------------------
class Registry
{
public:
	static Registry &		Instance()
	{
		static Registry s_stInstance;
		return s_stInstance;
	}

	RECORD *				Find( const char * i_strName )
	{
		if( i_strName == NULL || i_strName[0] == 0 )
		{
			return NULL;
		}
		std::map<std::string, RECORD>::iterator it = m_stByName.find( std::string( i_strName ) );
		if( it == m_stByName.end() )
		{
			return NULL;
		}
		return & it->second;
	}

	RECORD *				FindByUser( const std::string & strUserNo )
	{
		std::map<std::string, std::string>::iterator it = m_stClanOf.find( strUserNo );
		if( it == m_stClanOf.end() )
		{
			return NULL;
		}
		return Find( it->second.c_str() );
	}

	RECORD *				Create( const char * i_strName, const std::string & strUserNo, const char * i_strNick )
	{
		RECORD stRecord;
		stRecord.dwId				= m_dwNextId ++;
		stRecord.strName			= i_strName;
		stRecord.strOwnerUserNo		= strUserNo;
		stRecord.strOwner			= i_strNick;
		stRecord.strMsg				= "";
		stRecord.dwWin				= 0;
		stRecord.dwLose				= 0;
		stRecord.dwEmblemBack		= 0;
		stRecord.dwEmblem			= 0;
		stRecord.dwEmblemBackId		= 0;
		stRecord.dwEmblemId			= 0;

		MEMBER stMember;
		stMember.strUserNo			= strUserNo;
		stMember.strNick			= i_strNick;
		stMember.dwGrade			= 0;
		stMember.dwWin				= 0;
		stMember.dwLose				= 0;
		stRecord.members.push_back( stMember );

		m_stByName[ stRecord.strName ]	= stRecord;
		m_stClanOf[ strUserNo ]			= stRecord.strName;
		return Find( stRecord.strName.c_str() );
	}

	// Removes one member. i_pbDisbanded comes back TRUE when the clan had no
	// members left and has been erased.
	bool					Leave( const std::string & strUserNo, bool * i_pbDisbanded )
	{
		if( i_pbDisbanded != NULL )
		{
			* i_pbDisbanded = false;
		}
		RECORD * pClan = FindByUser( strUserNo );
		if( pClan == NULL )
		{
			return false;
		}
		for( size_t i = 0; i < pClan->members.size(); ++i )
		{
			if( pClan->members[i].strUserNo == strUserNo )
			{
				pClan->members.erase( pClan->members.begin() + static_cast<std::vector<MEMBER>::difference_type>( i ) );
				break;
			}
		}
		m_stClanOf.erase( strUserNo );

		if( pClan->members.empty() )
		{
			m_stByName.erase( pClan->strName );
			if( i_pbDisbanded != NULL )
			{
				* i_pbDisbanded = true;
			}
			return true;
		}
		if( pClan->strOwnerUserNo == strUserNo )
		{
			// The owner left but the clan still has members: the first
			// remaining member takes the clan, so no clan is left ownerless.
			pClan->strOwnerUserNo	= pClan->members[0].strUserNo;
			pClan->strOwner			= pClan->members[0].strNick;
			pClan->members[0].dwGrade = 0;
		}
		return true;
	}

	bool					Join( const char * i_strName, const std::string & strUserNo, const char * i_strNick )
	{
		RECORD * pClan = Find( i_strName );
		if( pClan == NULL || FindByUser( strUserNo ) != NULL )
		{
			return false;
		}
		MEMBER stMember;
		stMember.strUserNo			= strUserNo;
		stMember.strNick			= i_strNick;
		stMember.dwGrade			= 1;
		stMember.dwWin				= 0;
		stMember.dwLose				= 0;
		pClan->members.push_back( stMember );
		m_stClanOf[ strUserNo ]		= pClan->strName;
		return true;
	}

	// Kicks a member by nick. The result byte is the one 645 carries, so the
	// client prints its own message for each case (see Service/Clan.h).
	unsigned char			Kick( const std::string & strUserNo, const char * i_strTargetNick )
	{
		RECORD * pClan = FindByUser( strUserNo );
		if( pClan == NULL )
		{
			return 1;		// "You are not a member of any clan."
		}
		if( pClan->strOwnerUserNo != strUserNo )
		{
			return 4;		// "You do not have permission to kick this member."
		}
		if( i_strTargetNick == NULL || i_strTargetNick[0] == 0 )
		{
			return 2;		// "Member not found."
		}
		if( pClan->strOwner == std::string( i_strTargetNick ) )
		{
			return 5;		// "You cannot kick yourself."
		}
		for( size_t i = 0; i < pClan->members.size(); ++i )
		{
			if( pClan->members[i].strNick == i_strTargetNick )
			{
				std::string strTarget = pClan->members[i].strUserNo;
				pClan->members.erase( pClan->members.begin() + static_cast<std::vector<MEMBER>::difference_type>( i ) );
				m_stClanOf.erase( strTarget );
				return 0;	// "[%s] has been kicked out of the clan."
			}
		}
		return 3;			// "This player is not in your clan."
	}

	// Applies the four emblem numbers 648 sends. Only the owner may.
	bool					SetMark( const std::string & strUserNo, unsigned int dwBack, unsigned int dwBackId,
									unsigned int dwEmblem, unsigned int dwEmblemId )
	{
		RECORD * pClan = FindByUser( strUserNo );
		if( pClan == NULL || pClan->strOwnerUserNo != strUserNo )
		{
			return false;
		}
		pClan->dwEmblemBack		= dwBack;
		pClan->dwEmblemBackId	= dwBackId;
		pClan->dwEmblem			= dwEmblem;
		pClan->dwEmblemId		= dwEmblemId;
		return true;
	}

	// Renames a clan. Only the owner may, the name keeps the client's own rule
	// (4 to 16 characters, no spaces) and must not be taken. Every member's
	// index has to move with it, because the name is the key.
	bool					Rename( const std::string & strUserNo, const char * i_strName )
	{
		RECORD * pClan = FindByUser( strUserNo );
		if( pClan == NULL || pClan->strOwnerUserNo != strUserNo )
		{
			return false;
		}
		if( i_strName == NULL )
		{
			return false;
		}
		const std::string strNew( i_strName );
		if( strNew.size() < 4 || strNew.size() > 16 || strNew.find( ' ' ) != std::string::npos )
		{
			return false;
		}
		if( Find( i_strName ) != NULL )
		{
			return false;
		}

		RECORD stCopy			= * pClan;
		m_stByName.erase( stCopy.strName );
		stCopy.strName			= strNew;
		m_stByName[ stCopy.strName ] = stCopy;

		for( size_t i = 0; i < stCopy.members.size(); ++i )
		{
			m_stClanOf[ stCopy.members[i].strUserNo ] = stCopy.strName;
		}
		return true;
	}

	// Places a record that came from the database. The clan number and the
	// counters belong to the database, so they are stored as read, and the
	// id counter is kept ahead of whatever arrives.
	RECORD *				Load( const RECORD & i_stRecord )
	{
		m_stByName[ i_stRecord.strName ] = i_stRecord;
		for( size_t i = 0; i < i_stRecord.members.size(); ++i )
		{
			m_stClanOf[ i_stRecord.members[i].strUserNo ] = i_stRecord.strName;
		}
		if( i_stRecord.dwId >= m_dwNextId )
		{
			m_dwNextId				= i_stRecord.dwId + 1;
		}
		return & m_stByName[ i_stRecord.strName ];
	}

	// Adds one member row that came from the database to the clan it belongs
	// to. The member read and the clan read are two procedures, so the rows
	// arrive after the record does.
	bool					AddMember( const char * i_strName, const MEMBER & i_stMember )
	{
		RECORD * pClan = Find( i_strName );
		if( pClan == NULL )
		{
			return false;
		}
		if( pClan->FindMember( i_stMember.strUserNo ) != NULL )
		{
			return true;
		}
		pClan->members.push_back( i_stMember );
		m_stClanOf[ i_stMember.strUserNo ] = pClan->strName;
		return true;
	}

private:
							Registry() : m_dwNextId( 1 ) {}

	std::map<std::string, RECORD>
							m_stByName;
	std::map<std::string, std::string>
							m_stClanOf;
	unsigned int			m_dwNextId;
};

static inline				Registry *
REGISTRY()					{ return & Registry::Instance(); }

} /* Clan */				} /* GameServer */
