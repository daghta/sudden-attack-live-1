#pragma once

//
// Quest / mission packets.
//
// The codes are the client's own numbering, read out of CShell.dll
// (md5 5467eece716992ec2b609c45b88ea035):
//
//   client -> server  721 RequestMission     8 bytes
//                     723 RequestQuestRecord 8 bytes
//                     725 QuestGiveUp        8 bytes
//                     727 QuestComplete      8 bytes
//   server -> client  722 MissionAssigned   52 bytes
//                     724 QuestRecord       40 bytes (the client enforces
//                                            `cmp word ptr [edi],0x28`)
//                     726 QuestGiveUpResult 24 bytes
//                     728 QuestCompleteResult 32 bytes
//
// Every packet has the usual 4 byte header {u16 size, u16 opcode} from CPacket,
// so the payload starts at +4 and the offsets below are absolute in the packet.
//
// Client handler addresses, for anyone checking a field against the binary:
//   722 0x10159955   724 0x101599ef   726 0x10159a74   728 0x10159ad0
// Client senders:
//   721 0x101511c0   723 0x10151210   725 0x10150f00   727 0x10150eb0
//

#ifdef _SERVER

	#include "../../../Jolyo/NJean/Application/Packet.h"

#elif _TESTCLIENT

	#include "../../../../SAClient/Network/NJean/Application/Packet.h"

#else

	#include "../../Lib_Network/NJean/Application/Packet.h"

#endif

namespace Packet {			namespace Service {			namespace Quest {

enum						{ s_nQuestCode = 720 };

//
// 721 RequestMission. The client sends the quest id it wants to accept.
//
struct CN_RequestMission
:	public					CPacket
{
	enum					{ s_nCode = s_nQuestCode + 1 };

							CN_RequestMission()
							:	CPacket( sizeof( CN_RequestMission ), s_nCode ) {}

	int						m_nQuestId;
};

//
// 723 RequestQuestRecord. The client asks for the record of one of its four
// slots. The payload is the 1 based slot number (the client calls this right
// after a give up result with slot + 1).
//
//
// 690 QuestPanel. The catalog panel's own request: the client sends mode 3
// when the panel opens (rate limited to one every 15 s), and mode 1 or 2
// from the Accept and Claim buttons. Six bytes.
//
struct CN_QuestPanel
:	public					CPacket
{
	enum					{ s_nCode = 690 };
	enum					{ E_MODE_ACCEPT = 1, E_MODE_CLAIM = 2, E_MODE_REFRESH = 3 };

	unsigned char			m_byMode;			// +4, 3 refresh, 1 accept, 2 claim
	unsigned char			m_byRow;			// +5, 1 based row, 0 on refresh
};

struct CN_RequestQuestRecord
:	public					CPacket
{
	enum					{ s_nCode = s_nQuestCode + 3 };

							CN_RequestQuestRecord()
							:	CPacket( sizeof( CN_RequestQuestRecord ), s_nCode ) {}

	int						m_nSlot;
};

//
// 725 QuestGiveUp. Payload is the quest id.
//
struct CN_QuestGiveUp
:	public					CPacket
{
	enum					{ s_nCode = s_nQuestCode + 5 };

							CN_QuestGiveUp()
							:	CPacket( sizeof( CN_QuestGiveUp ), s_nCode ) {}

	int						m_nQuestId;
};

//
// 727 QuestComplete. Payload is the quest id. The client asks, the server
// decides: the answer is 728 with result 0 for granted.
//
struct CN_QuestComplete
:	public					CPacket
{
	enum					{ s_nCode = s_nQuestCode + 7 };

							CN_QuestComplete()
							:	CPacket( sizeof( CN_QuestComplete ), s_nCode ) {}

	int						m_nQuestId;
};

//
// 722 MissionAssigned. Result 0 is the only value the client acts on: its
// handler switches on the byte and only case 0 reaches the panel update.
//
//   +4   unsigned char  result
//   +8   int            slot       1..4, the client subtracts one
//   +0xc int            questId    250100..250599, the client range checks it
//   +0x10 int           target     shown in the panel's "Name (0/N)" line
//   +0x14 int           reserved   (passed to the panel, not used)
//   +0x18..+0x24        reserved   zero
//   +0x28 int           current    progress text "current/target"
//   +0x2c int           target     the client only draws it when this is > 0
//   +0x30 int           reserved   zero
//
struct SN_MissionAssigned
:	public					CPacket
{
	enum					{ s_nCode = s_nQuestCode + 2 };
	enum					{ E_RESULT_SUCCESS = 0, E_RESULT_FAIL = 1, E_RESULT_FULL = 2, E_RESULT_ALREADY = 3 };


	unsigned char			m_byResult;
	unsigned char			m_aPad0[ 3 ];

	int						m_nSlot;
	int						m_nQuestId;
	int						m_nTarget;
	int						m_nReserved14;
	int						m_nReserved18;
	int						m_nReserved1C;
	int						m_nReserved20;
	int						m_nReserved24;
	int						m_nCurrent;
	int						m_nTarget2;
	int						m_nReserved30;
};

//
// 724 QuestRecord. Exactly 40 bytes: the client rejects anything else.
//
//   +4   unsigned char  type      1 or 2 make the client treat the slot as
//                                 active; anything else marks it inactive
//   +8   int            slot      1..4
//   +0xc int            questId-1 (the client adds one before range checking)
//   +0x10 int           current
//   +0x14 int           target
//   +0x18 int           current   (the panel's text uses this copy)
//   +0x1c..+0x24        reserved
//
struct SN_QuestRecord
:	public					CPacket
{
	enum					{ s_nCode = s_nQuestCode + 4 };
	enum					{ E_TYPE_INACTIVE = 0, E_TYPE_ACTIVE = 1, E_TYPE_DONE = 2 };


	unsigned char			m_byType;
	unsigned char			m_aPad0[ 3 ];

	int						m_nSlot;
	int						m_nQuestIdMinusOne;
	int						m_nCurrent;
	int						m_nTarget;
	int						m_nCurrent2;
	int						m_nReserved1C;
	int						m_nReserved20;
	int						m_nReserved24;
};

//
// 726 QuestGiveUpResult. Result 0 means the slot is free again.
//
struct SN_QuestGiveUpResult
:	public					CPacket
{
	enum					{ s_nCode = s_nQuestCode + 6 };
	enum					{ E_RESULT_SUCCESS = 0, E_RESULT_FAIL = 1 };


	unsigned char			m_byResult;
	unsigned char			m_aPad0[ 3 ];

	int						m_nQuestId;
	int						m_nSlot;
	int						m_nReserved10;
	int						m_nReserved14;
};

//
// 728 QuestCompleteResult. Result 0 means the reward was granted.
//
struct SN_QuestCompleteResult
:	public					CPacket
{
	enum					{ s_nCode = s_nQuestCode + 8 };
	enum					{ E_RESULT_SUCCESS = 0, E_RESULT_FAIL = 1, E_RESULT_NOT_ENOUGH = 2 };


	unsigned char			m_byResult;
	unsigned char			m_aPad0[ 3 ];

	int						m_nQuestId;
	int						m_nSlot;
	int						m_nCurrent;
	int						m_nTarget;
	int						m_nReward;
	int						m_nReserved1C;
};

//
// 692 QuestCatalog. The REVO quest panel's rows, sent by us, in our words.
//
// OPCODE 692, PACKET LENGTH 742 - not the other way round. The dispatcher
// reads the opcode from [edi+2] (0x10155558) and the length from [edi]
// (0x10156b68), so `cmp word ptr [edi],0x2e6` is a length check on 692's
// handler at 0x10156b55.
//
// That handler requires the flag at 0x10306908 (set when the quest screen
// opens) and the length to be exactly 742 before it calls 0x10029390. The loader rejects a count of 0 or
// more than 2, and rejects first + count above 15, so fifteen rows take eight
// packets and the last one carries a single row.
//
//   +4    unsigned char  first row index, 0 based
//   +5    unsigned char  rows in this packet, 1 or 2
//   +6    char[97]       row 1 title, NUL terminated
//   +0x67 char[271]      row 1 description, NUL terminated
//   +0x176 char[97]      row 2 title
//   +0x1d7 char[271]     row 2 description
//   total 742 bytes
//
struct SN_QuestCatalog
:	public					CPacket
{
	enum					{ s_nCode = 692 };
	enum					{ s_nTitleSize = 0x61, s_nDescSize = 0x10f };
	enum					{ s_nRowSize = s_nTitleSize + s_nDescSize };
	enum					{ s_nMaxRows = 2, s_nRowsTotal = 15 };
	enum					{ s_nSize = 4 + 2 + s_nMaxRows * s_nRowSize };	// 742

	struct Row
	{
		char				szTitle[ s_nTitleSize ];
		char				szDesc[ s_nDescSize ];
	};

	unsigned char			m_byFirst;
	unsigned char			m_byCount;
	Row						m_aRow[ s_nMaxRows ];
};

//
// 691 QuestState. The panel's per row numbers, also sent only in answer to the
// client's 723 and always after the 692 set.
//
// The payload is TEXT, not a struct. The handler at 0x10029470 copies a fixed
// 640 bytes (0xa0 dwords, 0x100294e3) from packet+0x18 into a stack buffer and
// walks it with strtol, so this packet is 664 bytes whatever the blob uses and
// the rest is NUL padding.
//
//   +0x18  char[640]  "h,h,h,h,h,h,h,h,h," then up to fifteen
//                     "current,target,state,reward,0,0," in catalog order
//
// Every value ends with a comma (0x10029552, 0x100295c4, 0x1002960d,
// 0x10029698). Parsing stops at the first byte that is not a digit or at a
// missing comma; a malformed value is not applied at all (0x1002975a).
// The first value of a row must be greater than zero (0x10029740), and rows
// land at 0x10303c48 + index*24 (0x10029823), so rows are positional: only a
// leading run of missions can be described.
//
// Nine leading integers go to 0x10303db0..0x10303dd0 (0x10029825, 0x10029833,
// 0x10029805). Their meaning is not established; zero is accepted and the draw
// path only adds them into a summary line.
//
struct SN_QuestState
:	public					CPacket
{
	enum					{ s_nCode = 691 };
	enum					{ s_nPadSize = 0x14 };		// +4 .. +0x17, unused
	enum					{ s_nTextSize = 0x280 };	// 640, copied blindly
	enum					{ s_nSize = 4 + s_nPadSize + s_nTextSize };	// 664

	char					m_szPad[ s_nPadSize ];
	char					m_szText[ s_nTextSize ];
};

} /* Quest */				} /* Service */				} /* Packet */
