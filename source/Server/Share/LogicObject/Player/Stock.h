#pragma once

#include "./Type.h"

namespace LogicObject {		namespace Player {

struct Stock //角色的称呼和级别
{
	typedef					::LogicObject::Player::Type
							TYPE;

							Stock();

	void					SetNick( const char * i_strNick );
	const char *			GetNick() const;

	unsigned char			m_byGrade;

	// The 21 achievement values the client shows, in the order the four
	// packets carry them (661 x6, 662 x4, 663 x6, 664 x5). Read from the
	// database when the player reaches READY, moved at match end, written
	// back at match end. See docs/04-achievements.md for the id to slot
	// table and the addresses it was read from.
	enum					{ s_nAchCount = 21 };
	int						m_nAch[ s_nAchCount ];
	// False until the values have actually been read from the database.
	// A match end must not write zeros over a player's stored values just
	// because the read failed or has not come back yet.
	bool					m_bAchLoaded;

private:
	char					m_strNick[ TYPE::s_nUserNick ];
};

} /* Player */				} /* LogicObject */