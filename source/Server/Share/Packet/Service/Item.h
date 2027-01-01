#pragma once

// ===========================================================================
//  Service/Item.h - the shop block the revo client speaks.
//
//  Read from SAREVO/game/CShell.dll, 3,973,120 bytes,
//  md5 5467eece716992ec2b609c45b88ea035, image base 0x10000000.
//  Section map: .text VMA 0x10001000 at file offset 0x400, .rdata VMA
//  0x10259000 at file offset 0x257800.
//
//  The receive dispatcher is 0x10155510: for commands 302 and up it indexes
//  the byte table at 0x1015ab10 with command - 0x12e and jumps through
//  0x1015a848. Every handler address below is a target of that table.
//
//  The header is 4 bytes: short length at +0, short command at +2. Length
//  counts the header, and the client pads a payload to an even size, which is
//  why the empty packets carry two pad bytes and are 6 long.
//
//  Step 1 of the shop: the catalogue (587/588/589), the enter ack (702) and
//  the exit answer (704). The buy and inventory messages are not here yet.
// ===========================================================================

#ifdef _SERVER

	#include "../../../Jolyo/NJean/Application/Packet.h"

#elif _TESTCLIENT

	#include "../../../../SAClient/Network/NJean/Application/Packet.h"

#else

	#include "../../Lib_Network/NJean/Application/Packet.h"

#endif

namespace Packet {			namespace Service {			namespace Item {

enum						{ s_nItemCode = 700 };

// ---------------------------------------------------------------------------
//  700 CN_EnterShop - client -> server, 6 bytes.
//  Sender 0x1014fc40: writes 0x02bc at +2, 6 at +0, and the one payload byte
//  at +4, which is 1 when the shop was opened from training (return screen
//  10). Log: "[NETWORK] Send EnterShop fromTraining=%d returnScreen=%d".
//  The server answers 702, then the catalogue.
// ---------------------------------------------------------------------------
struct CN_EnterShop
:	public					CPacket
{
	enum					{ s_nCode = s_nItemCode + 0 };

	unsigned char			m_byFromTraining;
	unsigned char			m_byPad[ 1 ];
};

// ---------------------------------------------------------------------------
//  587 SN_ShopCount - the catalogue begins, 8 bytes.
//  Handler 0x101568d1: stores the count at +4 as the number of 588 records
//  that will follow, bumps a serial, and starts a stream. The client clears
//  its list here. Log: "[NETWORK] Shop list begin - %d items (serial=%u)".
// ---------------------------------------------------------------------------
struct SN_ShopCount
:	public					CPacket
{
	enum					{ s_nCode = 587 };

	int						m_nCount;
};

// ---------------------------------------------------------------------------
//  588 SN_ShopItem - one catalogue row, 36 bytes (32-byte payload), one
//  Handler 0x1015698e copies these fields into a 44-byte record and appends
//  packet per row. Handler 0x1015698e copies these fields into a 44-byte
//  record of its own and appends it; there is no lookup and no error path in
//  it, so an index the client does
//  not know is stored all the same. The period and the price become the pair
//  the buy popup passes to the buy call (read at item+0x80 as 8-byte pairs:
//  period first, then price).
//
//  Offsets in the packet: +4 class1, +5 class2 first letter, +6 class2 second
//  letter, +7 pad, +8 item index (int), +0xc period in days, +0x10 default
//  flag, +0x11 on-sale flag, +0x12 pad, +0x14 price, +0x18 sort, +0x1c and
//  +0x20 are copied and never read by the shop list - send 0.
// ---------------------------------------------------------------------------
struct SN_ShopItem
:	public					CPacket
{
	enum					{ s_nCode = 588 };

	unsigned char			m_byClass1;
	unsigned char			m_byClass2A;
	unsigned char			m_byClass2B;
	unsigned char			m_byPad7;

	int						m_nItemIndex;
	int						m_nPeriod;

	unsigned char			m_byDefault;
	unsigned char			m_byOnSale;
	unsigned char			m_byPad12[ 2 ];

	int						m_nPrice;
	int						m_nSort;
	int						m_nUnknown1C;
	int						m_nUnknown20;
};

// ---------------------------------------------------------------------------
//  589 SN_ShopEnd - the catalogue ends, no payload.
//  Handler 0x10160940: refuses to apply anything unless a stream is active,
//  then compares the number of queued records with the count from 587 and
//  applies the whole list at once. A partial stream therefore shows nothing,
//  and a count that does not match the records sent is the same as no shop.
// ---------------------------------------------------------------------------
struct SN_ShopEnd
:	public					CPacket
{
	enum					{ s_nCode = 589 };

	unsigned char			m_byPad[ 2 ];
};

// ---------------------------------------------------------------------------
//  702 SN_EnterShop - the client may enter the shop, no payload.
//  Handler 0x1015937e: this, not the catalogue, is what moves the client off
//  the main screen. Without it the player never leaves the lobby screen.
// ---------------------------------------------------------------------------
struct SN_EnterShop
:	public					CPacket
{
	enum					{ s_nCode = s_nItemCode + 2 };

	unsigned char			m_byPad[ 2 ];
};

// ---------------------------------------------------------------------------
//  704 - the exit. The client sends it and the server answers with the same
//  command number; the client's own member is 32 bytes, so the answer is 32.
//
//  Client -> server, sender 0x1014ff00: +4 byte 0, four zero dwords at +8,
//  +0x18 the "return screen was 10" flag. The server reads only the flag.
//
//  Server -> client, handler 0x10159465: +4 result (0 success, 1 not exist,
//  2 deficit, 3 db), +8 money after the shop (int64), +0x10 cash after the
//  shop (int64), +0x18 return screen (1 = back to the room). The client stays
//  on the shop screen until this arrives.
// ---------------------------------------------------------------------------
struct CN_ExitShop
:	public					CPacket
{
	enum					{ s_nCode = s_nItemCode + 4 };

	unsigned char			m_byResult;
	unsigned char			m_byPad4[ 3 ];

	int						m_nMoneyLow;
	int						m_nMoneyHigh;
	int						m_nCashLow;
	int						m_nCashHigh;

	unsigned char			m_byReturnScreen;
	unsigned char			m_byPad19[ 3 ];
};

struct SN_ExitShop
:	public					CPacket
{
	enum					{ s_nCode = s_nItemCode + 4 };

	enum					E_RESULT { SUCCESS = 0, FAIL_NOT_EXIST, FAIL_DEFICIT, FAIL_DB };

	unsigned char			m_byResult;
	unsigned char			m_byPad4[ 3 ];

	__int64					m_llMoney;
	__int64					m_llCash;

	unsigned char			m_byReturnScreen;
	unsigned char			m_byPad19[ 3 ];
};


// ---------------------------------------------------------------------------
//  707 CQ_Buy - the client's purchase request, 28 bytes.
//  Sender 0x1014ee60 (CNetwork::CS_BuyItem): the log string it carries is
//  "[NETWORK] Send BuyItem %c|%c%c Idx(%d) Period(%d) Price(%d) Default(%d),
//  Display(%d), Cash(%d)". The client builds this packet in the command block
//  at +0xee0, and its own command table registers that block as
//  (OPCODE<<16)|SIZE = 0x02c3001c, i.e. opcode 707, size 28.
//
//  +4 class1, +5/+6 the class pair, +7 pad, +8 item index (16-bit), +0xa pad,
//  +0xc period in days, +0x10 default flag ('Y'/'N'), +0x11 display flag
//  ('Y'/'N'), +0x12 pad, +0x14 the price the client was shown, +0x18 cash
//  flag.
//
//  The price is carried, but the sale is made against the catalogue row the
//  server itself sent: a client-supplied price is a claim, not a price.
// ---------------------------------------------------------------------------
struct CQ_Buy
:	public					CPacket
{
	enum					{ s_nCode = s_nItemCode + 7 };

	unsigned char			m_byClass1;
	unsigned char			m_stClass2[ 2 ];
	unsigned char			m_byPad7;

	unsigned short			m_nIndex;
	unsigned char			m_byPad0A[ 2 ];

	int						m_nPeriod;

	unsigned char			m_cDefault;
	unsigned char			m_cDisplay;
	unsigned char			m_byPad12[ 2 ];

	int						m_nPrice;

	unsigned char			m_cCash;
	unsigned char			m_byPad19[ 3 ];
};

// ---------------------------------------------------------------------------
//  708 SA_Buy - the answer the client waits for, 24 bytes.
//  Handler 0x101595d8 logs "[NETWORK] Recv BuyItem  Result(%d)  Money(%.0f)
//  Cash(%.0f)": +4 result byte, +8 money after the sale (int64), +0x10 cash
//  after the sale (int64). Until it arrives the client sits on the
//  "Purchasing [item] ..." notice it opened when it sent 707.
//
//  Result codes are the client's own: 0 success, 1 not exist, 2 already
//  owned, 3 not enough money, 4..6 database failures.
// ---------------------------------------------------------------------------
struct SA_Buy
:	public					CPacket
{
	enum					{ s_nCode = s_nItemCode + 8 };

	enum					E_RESULT { SUCCESS = 0, FAIL_NOT_EXIST, FAIL_OWN, FAIL_DEFICIT,
									   FAIL_DB1, FAIL_DB2, FAIL_DB3 };

	unsigned char			m_byResult;
	unsigned char			m_byPad4[ 3 ];

	__int64					m_llMoney;
	__int64					m_llCash;
};

// ---------------------------------------------------------------------------
//  The lengths the client expects, checked at compile time so a later edit
//  cannot quietly move a field. Each number is the client's own: 6 for an
//  empty packet, 8 for the count, 36 for a row (32-byte payload), 32 for the
//  exit answer.
// ---------------------------------------------------------------------------
#if defined( _MSC_VER ) && _MSC_VER >= 1900
static_assert( sizeof( CN_EnterShop ) == 6,		"700 must stay 6 bytes" );
static_assert( sizeof( SN_ShopCount ) == 8,		"587 must stay 8 bytes" );
static_assert( sizeof( SN_ShopItem ) == 36,		"588 must stay 36 bytes" );
static_assert( sizeof( SN_ShopEnd ) == 6,		"589 must stay 6 bytes" );
static_assert( sizeof( SN_EnterShop ) == 6,		"702 must stay 6 bytes" );
static_assert( sizeof( SN_ExitShop ) == 32,		"704 must stay 32 bytes" );
static_assert( sizeof( CQ_Buy ) == 28,			"707 must stay 28 bytes" );
static_assert( sizeof( SA_Buy ) == 24,			"708 must stay 24 bytes" );
#endif

} /* Item */				} /* Service */				} /* Packet */
