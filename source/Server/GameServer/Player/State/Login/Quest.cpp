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
	if( stSlot.nSlotId <= 0 )
	{
		return;				// display only: it has no id the panel accepts
	}

	Q::SN_MissionAssigned *	pAck = ::Packet::Builder::Build< Q::SN_MissionAssigned >();
	ZeroPacket( pAck, sizeof( Q::SN_MissionAssigned ) );
	pAck->SetLength( sizeof( Q::SN_MissionAssigned ) );
	pAck->SetCommand( Q::SN_MissionAssigned::s_nCode );

	pAck->m_byResult		= Q::SN_MissionAssigned::E_RESULT_SUCCESS;
	pAck->m_nSlot			= i_nSlot + 1;
	//
	// The panel wants an id from the client's own 2501xx block here, not our
	// catalogue id: 722 range-checks it against 250100..250599 (0x100ada26)
	// and then reads the mission's texts from that block. A row with no slot id
	// is display only and never reaches this function.
	//
	pAck->m_nQuestId		= stSlot.nSlotId;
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
// Every board that has a mission gets its assignment announced, one 722 each.
//
// AssignNext fills every empty board it can and returns HOW MANY it filled -
// not a slot index. Reading that number as a slot was a real bug: with three
// boards occupied it returned 3, which is the fourth board, so only Black Ops
// was ever announced and the other two never reached the client. The count is
// ignored here and the four slots are walked instead.
//
void
Lobby::sendQuestBoards( Memento * i_pMemento )
{
	Quest::User *			pUser = QuestMgr::FindOrCreate( i_pMemento->GetUserNo().GetCSTR() );
	if( pUser == NULL )
	{
		return;
	}

	QuestMgr::AssignNext( * pUser );

	int						nSent = 0;
	for( int i = 0; i < Quest::s_nMaxSlots; i++ )
	{
		if( pUser->aSlot[ i ].nState == Quest::E_STATE::EMPTY )
		{
			continue;
		}
		if( pUser->aSlot[ i ].nSlotId <= 0 )
		{
			continue;
		}
		this->sendQuestAssigned( i_pMemento, i );
		nSent++;
	}

	STRING					strLog;
	strLog.Printf( "Quest\tboards user=%s sent=%d\r\n",
				   i_pMemento->GetUserNo().GetCSTR(), nSent );
	::Dispatcher::ICONSOLE()->Write( strLog );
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

	Quest::RollDay( * pUser, QuestList::Definitions(), QuestList::Count(), QuestMgr::Today() );

	//
	// The request fills every board that has nothing on it and announces each
	// one, not just the slot that was asked for: the client draws a board from
	// its assignment, and a board it never hears about stays empty.
	//
	this->sendQuestBoards( i_pMemento );

	//
	// No 724 here on purpose. The panel draws the mission from the 722 above,
	// and a 724 sent after it blanks the row that was just assigned: proven on
	// the real client, where 722 alone shows the mission and 722 followed by
	// 724 leaves the panel empty. 724 stays in Quest.h for anything that needs
	// the record later, but the panel path must not send it.
	//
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
		// no 724: see onQuestRecord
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
		// The money is paid by QuestMgr::Claim, in the same stored-procedure
		// call that records the mission as done, and the new balance comes
		// back into the total. Adding it here as well would pay it twice;
		// adding it only here is what lost it at the next login, because the
		// login rebuilds the total from the database.

		// no 724: see onQuestRecord

		STRING				strLog;
		strLog.Printf( "Quest\tclaim user=%s id=%d reward=%d\r\n",
					   i_pMemento->GetUserNo().GetCSTR(), pReq->m_nQuestId,
					   nReward );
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
