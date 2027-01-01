#include "StdAfx.h"

#include "./Lobby.h"
//
// Lobby.h only forward declares Memento, so the type has to be complete here:
// GetUserNo() and GetPlayer() are called on it below.
//
#include "../../Memento.h"
#include "../../../IPlayer.h"
#include "../../../ICaster.h"
#include "../../../ILog.h"
#include "../../../Player/IResult.h"
#include "../../../../Share/Packet/Builder.h"
#include "../../../../Share/Packet/Service/Quest.h"
#include "../../../../Dispatcher/IConsole.h"
#include "./QuestState.h"
#include "./QuestList.h"
#include "./QuestMgr.h"

namespace GameServer {		namespace Player {			namespace State {
namespace Login {

//
// Builder::Build reuses one static buffer and calls no constructor, so every
// byte of a packet has to be written before it goes out. This helper takes a
// void* so the intent is obvious and no "clearing a non trivial type" warning
// fires on the packet structs.
//
namespace {
inline void ZeroPacket( void * i_pBuffer, size_t i_nSize )
{
	memset( i_pBuffer, 0, i_nSize );
}
} /* anonymous */

//
// The 4 byte header is not zeroed by Builder::Build, and neither is the rest
// of the buffer, so every field below is written on every send.
//
void
Lobby::sendQuestAssigned( Memento * i_pMemento, int i_nSlot )
{
	namespace				Q = ::Packet::Service::Quest;

	Quest::User *			pUser = QuestMgr::FindOrCreate( i_pMemento->GetUserNo().GetCSTR() );
	if( pUser == NULL || i_nSlot < 0 || i_nSlot >= Quest::s_nMaxSlots )
	{
		return;
	}

	Quest::Slot &			stSlot = pUser->aSlot[ i_nSlot ];
	if( stSlot.nState == Quest::E_STATE::EMPTY )
	{
		return;
	}

	Q::SN_MissionAssigned *	pAck = ::Packet::Builder::Build< Q::SN_MissionAssigned >();
	ZeroPacket( pAck, sizeof( Q::SN_MissionAssigned ) );
	pAck->SetLength( sizeof( Q::SN_MissionAssigned ) );
	pAck->SetCommand( Q::SN_MissionAssigned::s_nCode );

	pAck->m_byResult		= Q::SN_MissionAssigned::E_RESULT_SUCCESS;
	pAck->m_nSlot			= i_nSlot + 1;
	pAck->m_nQuestId		= stSlot.nQuestId;
	pAck->m_nTarget			= stSlot.nTarget;
	pAck->m_nCurrent		= stSlot.nCurrent;
	pAck->m_nTarget2		= stSlot.nTarget;

	ICASTER()->Cast( i_pMemento->GetPlayer(), pAck );

	STRING					strLog;
	strLog.Printf( "Quest\tassign user=%s slot=%d id=%d target=%d\r\n",
				   i_pMemento->GetUserNo().GetCSTR(), i_nSlot + 1,
				   stSlot.nQuestId, stSlot.nTarget );
	::Dispatcher::ICONSOLE()->Write( strLog );
}

//
// The 724 record. The client enforces the 40 byte length with
// `cmp word ptr [edi],0x28`, so the struct size is not negotiable.
//
void
Lobby::sendQuestRecord( Memento * i_pMemento, int i_nSlot )
{
	namespace				Q = ::Packet::Service::Quest;

	Quest::User *			pUser = QuestMgr::FindOrCreate( i_pMemento->GetUserNo().GetCSTR() );
	if( pUser == NULL || i_nSlot < 0 || i_nSlot >= Quest::s_nMaxSlots )
	{
		return;
	}

	Quest::Slot &			stSlot = pUser->aSlot[ i_nSlot ];

	Q::SN_QuestRecord *		pAck = ::Packet::Builder::Build< Q::SN_QuestRecord >();
	ZeroPacket( pAck, sizeof( Q::SN_QuestRecord ) );
	pAck->SetLength( sizeof( Q::SN_QuestRecord ) );
	pAck->SetCommand( Q::SN_QuestRecord::s_nCode );

	pAck->m_nSlot			= i_nSlot + 1;

	if( stSlot.nState == Quest::E_STATE::EMPTY )
	{
		pAck->m_byType		= Q::SN_QuestRecord::E_TYPE_INACTIVE;
	}
	else
	{
		pAck->m_byType		= ( stSlot.nState == Quest::E_STATE::DONE )
							? Q::SN_QuestRecord::E_TYPE_DONE
							: Q::SN_QuestRecord::E_TYPE_ACTIVE;
		pAck->m_nQuestIdMinusOne = stSlot.nQuestId - 1;
		pAck->m_nCurrent	= stSlot.nCurrent;
		pAck->m_nTarget		= stSlot.nTarget;
		pAck->m_nCurrent2	= stSlot.nCurrent;
	}

	ICASTER()->Cast( i_pMemento->GetPlayer(), pAck );
}

//
// 742: the catalog. Eight packets of two rows, the last one a single row.
// Sent only in answer to the client's 723, never at login: the dispatcher
// drops 742 unless the flag at 0x10306908 is set (0x10156b5d), and the quest
// screen sets that flag when it opens, which is the same moment it sends 723.
//
void
Lobby::sendQuestCatalog( Memento * i_pMemento )
{
	namespace				Q = ::Packet::Service::Quest;

	int						nCount = QuestList::Count();
	if( nCount <= 0 )
	{
		return;
	}
	if( nCount > Q::SN_QuestCatalog::s_nRowsTotal )
	{
		nCount				= Q::SN_QuestCatalog::s_nRowsTotal;
	}

	for( int nFirst = 0; nFirst < nCount; nFirst += Q::SN_QuestCatalog::s_nMaxRows )
	{
		int					nRows = ( nCount - nFirst >= Q::SN_QuestCatalog::s_nMaxRows )
								  ? Q::SN_QuestCatalog::s_nMaxRows : 1;

		Q::SN_QuestCatalog * pAck = ::Packet::Builder::Build< Q::SN_QuestCatalog >();
		ZeroPacket( pAck, sizeof( Q::SN_QuestCatalog ) );
		pAck->SetLength( sizeof( Q::SN_QuestCatalog ) );
		pAck->SetCommand( Q::SN_QuestCatalog::s_nCode );

		pAck->m_byFirst		= static_cast< unsigned char >( nFirst );
		pAck->m_byCount		= static_cast< unsigned char >( nRows );

		for( int r = 0; r < nRows; r++ )
		{
			const Quest::Definition * pDef = QuestList::At( nFirst + r );
			if( pDef == NULL )
			{
				continue;
			}
			strncpy( pAck->m_aRow[ r ].szTitle, pDef->szTitle, sizeof( pAck->m_aRow[ r ].szTitle ) - 1 );
			strncpy( pAck->m_aRow[ r ].szDesc,  pDef->szDesc,  sizeof( pAck->m_aRow[ r ].szDesc ) - 1 );
		}

		ICASTER()->Cast( i_pMemento->GetPlayer(), pAck );
	}

	STRING					strLog;
	strLog.Printf( "Quest\tcatalog user=%s rows=%d packets=%d\r\n",
				   i_pMemento->GetUserNo().GetCSTR(), nCount,
				   ( nCount + 1 ) / Q::SN_QuestCatalog::s_nMaxRows );
	::Dispatcher::ICONSOLE()->Write( strLog );
}


//
// 691: the panel's numbers. Must follow the whole 692 set: 692 only stages the
// text into 0x10305368, and the commit into the live table at 0x10303dd8
// happens in 691 (0x100297c1) when the validity bitmap is 0x7fff. The handler
// also clears 0x103068f9 and 0x103068fa (0x100294be, 0x100294ca), so anything
// sent after it is dropped until the panel re-arms them on the next open.
//
void
Lobby::sendQuestState( Memento * i_pMemento )
{
	namespace				Q = ::Packet::Service::Quest;

	Quest::User *			pUser = QuestMgr::FindOrCreate( i_pMemento->GetUserNo().GetCSTR() );
	if( pUser == NULL )
	{
		return;
	}

	Q::SN_QuestState *		pAck = ::Packet::Builder::Build< Q::SN_QuestState >();
	ZeroPacket( pAck, sizeof( Q::SN_QuestState ) );
	pAck->SetLength( sizeof( Q::SN_QuestState ) );
	pAck->SetCommand( Q::SN_QuestState::s_nCode );

	int						nLen = Quest::BuildStateBlob( * pUser, QuestList::Definitions(),
													   QuestList::Count(),
													   pAck->m_szText,
													   sizeof( pAck->m_szText ) - 1 );

	ICASTER()->Cast( i_pMemento->GetPlayer(), pAck );

	STRING					strLog;
	strLog.Printf( "Quest\tstate user=%s bytes=%d text=%d %s\r\n",
				   i_pMemento->GetUserNo().GetCSTR(), sizeof( Q::SN_QuestState ),
				   nLen, pAck->m_szText );
	::Dispatcher::ICONSOLE()->Write( strLog );
}

//
// 690: the catalog panel's own request. Mode 3 is what the panel sends when
// it opens, and the client clears its validity bitmap there, so the whole
// catalog has to go out again every time - a cached one will not do. Modes
// 1 and 2 are the Accept and Claim buttons and are answered with the state
// packet alone. Nothing may follow the 691 until the next 690.
//
void
Lobby::onQuestPanel( Memento * i_pMemento, PACKET * i_pPacket )
{
	namespace				Q = ::Packet::Service::Quest;

	Q::CN_QuestPanel *		pReq = static_cast< Q::CN_QuestPanel * >( i_pPacket );

	Quest::User *			pUser = QuestMgr::FindOrCreate( i_pMemento->GetUserNo().GetCSTR() );
	if( pUser == NULL )
	{
		return;
	}

	Quest::RollDay( * pUser, QuestList::Definitions(), QuestList::Count(), QuestMgr::Today() );

	STRING					strLog;
	strLog.Printf( "Quest\tpanel user=%s mode=%d row=%d\r\n",
				   i_pMemento->GetUserNo().GetCSTR(), ( int )pReq->m_byMode, ( int )pReq->m_byRow );
	::Dispatcher::ICONSOLE()->Write( strLog );

	if( pReq->m_byMode == Q::CN_QuestPanel::E_MODE_REFRESH )
	{
		this->sendQuestCatalog( i_pMemento );
		this->sendQuestState( i_pMemento );
		return;
	}

	int						nRow = ( int )pReq->m_byRow - 1;
	if( nRow < 0 || nRow >= QuestList::Count() )
	{
		this->sendQuestState( i_pMemento );
		return;
	}

	const Quest::Definition * pDef = & QuestList::Definitions()[ nRow ];

	if( pReq->m_byMode == Q::CN_QuestPanel::E_MODE_CLAIM )
	{
		int					nReward = 0;
		int					nSlot = -1;
		if( QuestMgr::Claim( * pUser, pDef->nId, & nReward, & nSlot ) )
		{
			::LogicObject::Player::Result * pResult =
				i_pMemento->GetPlayer()->GetResult()->GetTotalResult();
			pResult->m_llMoney += nReward;

			STRING				strClaim;
			strClaim.Printf( "Quest\tclaim user=%s id=%d reward=%d money=%I64d\r\n",
							 i_pMemento->GetUserNo().GetCSTR(), pDef->nId, nReward, pResult->m_llMoney );
			::Dispatcher::ICONSOLE()->Write( strClaim );
		}
	}

	//
	// Mode 1, accept: the mission is already sitting in a slot from the
	// catalog, so accepting only refreshes what the panel shows.
	//
	this->sendQuestState( i_pMemento );
}

//
// 723: the client asks for one slot. An empty slot is filled from Quest.ini
// first, so opening the panel is what hands out missions - no login hook and
// no timer needed.
//
void
Lobby::onQuestRecord( Memento * i_pMemento, PACKET * i_pPacket )
{
	namespace				Q = ::Packet::Service::Quest;

	Q::CN_RequestQuestRecord * pReq = static_cast< Q::CN_RequestQuestRecord * >( i_pPacket );

	int						nSlot = pReq->m_nSlot - 1;
	if( nSlot < 0 || nSlot >= Quest::s_nMaxSlots )
	{
		return;
	}

	Quest::User *			pUser = QuestMgr::FindOrCreate( i_pMemento->GetUserNo().GetCSTR() );
	if( pUser == NULL )
	{
		return;
	}

	//
	// The panel is open: this is the moment the catalog is wanted, and the
	// only moment the client will accept it.
	//
	this->sendQuestCatalog( i_pMemento );

	Quest::RollDay( * pUser, QuestList::Definitions(), QuestList::Count(), QuestMgr::Today() );

	//
	// After the 692 set and after the daily roll, in that order: the client
	// commits the catalog inside 691 (memcpy 0x1590 at 0x100297c1) and clears
	// its own receive flags there, so nothing is accepted after this packet
	// until the panel re-arms them.
	//
	this->sendQuestState( i_pMemento );

	//
	// ASSIGNMENT RUN: one mission, one category, fixed values.
	//
	// The catalogue run proved the catalogue is accepted and drawn nowhere,
	// so this run asks the other question: can an assignment put a mission in
	// front of the player at all. The id is 250100, the first group in the
	// client's own table (Headshots) - the client range-checks the id against
	// 250100..250599 before it accepts an assignment, which is why the old
	// 4011xx ids came back as "a snafu occurred ... ERROR CODE: 40112".
	//
	// The id is written here and not in Quest.ini on purpose: the missions
	// agent owns those ids, and this run must not move them. Quest.ini's own
	// slot data is left alone; this sends 722 and 724 for slot 1 directly.
	//
	{
		namespace			Q = ::Packet::Service::Quest;

		//
		// ASSIGNMENT RUN 2: three missions, three slots, three categories, and
		// no record packet at all.
		//
		// The isolation runs settled it: 722 alone fills the Combat panel and
		// moves the counter to 0/3, while 724 alone leaves the panel empty and
		// the counter at 0/5. The combined run was empty too - the record went
		// out last and wiped what the assignment had drawn. So the panel path
		// now sends assignments and nothing else.
		//
		// The three ids are the first id of the first three groups in the
		// client's own table (250100, 250200, 250300). Which panel each one
		// lands in is exactly what this run is asking: if the titles come out
		// as Headshot, something else and something else in three different
		// panels, the id group is the category. If they all land in Combat,
		// the category comes from somewhere else and we have learned that.
		//
		const int			aQuestId[ 4 ]	= { 250100, 250108, 250150, 250226 };
		const int			aSlot[ 4 ]		= { 1, 2, 3, 4 };
		const int			nTarget			= 3;

		for( int k = 0; k < 4; k ++ )
		{
			Q::SN_MissionAssigned * pAssign = ::Packet::Builder::Build< Q::SN_MissionAssigned >();
			ZeroPacket( pAssign, sizeof( Q::SN_MissionAssigned ) );
			pAssign->SetLength( sizeof( Q::SN_MissionAssigned ) );
			pAssign->SetCommand( Q::SN_MissionAssigned::s_nCode );
			pAssign->m_byResult		= Q::SN_MissionAssigned::E_RESULT_SUCCESS;
			pAssign->m_nSlot		= aSlot[ k ];
			pAssign->m_nQuestId		= aQuestId[ k ];
			pAssign->m_nTarget		= nTarget;
			pAssign->m_nCurrent		= 0;
			pAssign->m_nTarget2		= nTarget;
			ICASTER()->Cast( i_pMemento->GetPlayer(), pAssign );

			STRING				strOne;
			strOne.Printf( "Quest\tassignTest user=%s slot=%d id=%d target=%d\r\n",
						   i_pMemento->GetUserNo().GetCSTR(), aSlot[ k ], aQuestId[ k ], nTarget );
			::Dispatcher::ICONSOLE()->Write( strOne );
		}
	}
}

//
// 721: accept a specific mission. The slot is chosen by the server; the client
// only names the quest.
//
void
Lobby::onQuestAccept( Memento * i_pMemento, PACKET * i_pPacket )
{
	namespace				Q = ::Packet::Service::Quest;

	Q::CN_RequestMission *	pReq = static_cast< Q::CN_RequestMission * >( i_pPacket );

	Quest::User *			pUser = QuestMgr::FindOrCreate( i_pMemento->GetUserNo().GetCSTR() );
	if( pUser == NULL )
	{
		return;
	}

	Quest::RollDay( * pUser, QuestList::Definitions(), QuestList::Count(), QuestMgr::Today() );

	const Quest::Definition * pDef = QuestList::Find( pReq->m_nQuestId );
	if( pDef == NULL || pDef->bEnabled == false
		|| Quest::Held( * pUser, pReq->m_nQuestId ) )
	{
		return;
	}

	int						nSlot = Quest::FindFreeSlot( * pUser );
	if( nSlot < 0 )
	{
		Q::SN_MissionAssigned * pAck = ::Packet::Builder::Build< Q::SN_MissionAssigned >();
		ZeroPacket( pAck, sizeof( Q::SN_MissionAssigned ) );
		pAck->SetLength( sizeof( Q::SN_MissionAssigned ) );
		pAck->SetCommand( Q::SN_MissionAssigned::s_nCode );
		pAck->m_byResult	= Q::SN_MissionAssigned::E_RESULT_FULL;
		pAck->m_nQuestId	= pReq->m_nQuestId;
		ICASTER()->Cast( i_pMemento->GetPlayer(), pAck );
		return;
	}

	if( Quest::Assign( * pUser, nSlot, * pDef ) == false )
	{
		return;
	}
	this->sendQuestAssigned( i_pMemento, nSlot );
	this->sendQuestRecord( i_pMemento, nSlot );
}

//
// 725: give up. The answer frees the slot on the client.
//
void
Lobby::onQuestGiveUp( Memento * i_pMemento, PACKET * i_pPacket )
{
	namespace				Q = ::Packet::Service::Quest;

	Q::CN_QuestGiveUp *		pReq = static_cast< Q::CN_QuestGiveUp * >( i_pPacket );

	Quest::User *			pUser = QuestMgr::FindOrCreate( i_pMemento->GetUserNo().GetCSTR() );
	if( pUser == NULL )
	{
		return;
	}

	int						nSlot = -1;
	bool					bOk = QuestMgr::GiveUp( * pUser, pReq->m_nQuestId, & nSlot );

	Q::SN_QuestGiveUpResult * pAck = ::Packet::Builder::Build< Q::SN_QuestGiveUpResult >();
	ZeroPacket( pAck, sizeof( Q::SN_QuestGiveUpResult ) );
	pAck->SetLength( sizeof( Q::SN_QuestGiveUpResult ) );
	pAck->SetCommand( Q::SN_QuestGiveUpResult::s_nCode );
	pAck->m_byResult		= bOk ? Q::SN_QuestGiveUpResult::E_RESULT_SUCCESS
								 : Q::SN_QuestGiveUpResult::E_RESULT_FAIL;
	pAck->m_nQuestId		= pReq->m_nQuestId;
	pAck->m_nSlot			= nSlot + 1;
	ICASTER()->Cast( i_pMemento->GetPlayer(), pAck );

	if( bOk )
	{
		this->sendQuestRecord( i_pMemento, nSlot );
	}

	STRING					strLog;
	strLog.Printf( "Quest\tgiveup user=%s id=%d slot=%d ok=%d\r\n",
				   i_pMemento->GetUserNo().GetCSTR(), pReq->m_nQuestId, nSlot + 1, bOk ? 1 : 0 );
	::Dispatcher::ICONSOLE()->Write( strLog );
}

//
// 727: claim. The server decides, and only a slot whose counter reached its
// target is granted. The money moves here, on the total result, exactly like
// the shop moves it on a purchase.
//
void
Lobby::onQuestComplete( Memento * i_pMemento, PACKET * i_pPacket )
{
	namespace				Q = ::Packet::Service::Quest;

	Q::CN_QuestComplete *	pReq = static_cast< Q::CN_QuestComplete * >( i_pPacket );

	Quest::User *			pUser = QuestMgr::FindOrCreate( i_pMemento->GetUserNo().GetCSTR() );
	if( pUser == NULL )
	{
		return;
	}

	int						nReward = 0;
	int						nSlot	= -1;
	bool					bOk		= QuestMgr::Claim( * pUser, pReq->m_nQuestId, & nReward, & nSlot );

	Q::SN_QuestCompleteResult * pAck = ::Packet::Builder::Build< Q::SN_QuestCompleteResult >();
	ZeroPacket( pAck, sizeof( Q::SN_QuestCompleteResult ) );
	pAck->SetLength( sizeof( Q::SN_QuestCompleteResult ) );
	pAck->SetCommand( Q::SN_QuestCompleteResult::s_nCode );
	pAck->m_byResult		= bOk ? Q::SN_QuestCompleteResult::E_RESULT_SUCCESS
								 : Q::SN_QuestCompleteResult::E_RESULT_NOT_ENOUGH;
	pAck->m_nQuestId		= pReq->m_nQuestId;
	pAck->m_nSlot			= nSlot + 1;
	pAck->m_nReward			= nReward;
	ICASTER()->Cast( i_pMemento->GetPlayer(), pAck );

	if( bOk )
	{
		::LogicObject::Player::Result * pResult =
			i_pMemento->GetPlayer()->GetResult()->GetTotalResult();
		pResult->m_llMoney	+= nReward;

		this->sendQuestRecord( i_pMemento, nSlot );

		STRING				strLog;
		strLog.Printf( "Quest\tclaim user=%s id=%d reward=%d money=%I64d\r\n",
					   i_pMemento->GetUserNo().GetCSTR(), pReq->m_nQuestId,
					   nReward, pResult->m_llMoney );
		::Dispatcher::ICONSOLE()->Write( strLog );
	}
}

//
// Called from the lobby state's OnClose, so a user's slots do not outlive the
// session in memory.
//
void
Lobby::onQuestClose( Memento * i_pMemento )
{
	QuestMgr::Remove( i_pMemento->GetUserNo().GetCSTR() );
}

} /* Login */				} /* State */				} /* Player */				} /* GameServer */
