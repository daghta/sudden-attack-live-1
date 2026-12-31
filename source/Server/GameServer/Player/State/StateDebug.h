#pragma once

#include "../../../Dispatcher/IConsole.h"

// A query answer can arrive after the player has moved to a state that never
// asks anything, and the answer is then nobody's. Every OnResponse that used to
// be a bare DEBUG_BREAK now logs and returns instead: a debug break is right for
// a programmer's mistake, not for a race the protocol allows. Ready::OnResponse
// was the one that proved it - exit code 0x80000003 a second after READY killed
// the server and the client reported the connection as lost (run 52932880678).
// It deliberately does not touch the query object: several callers only have
// IQUERY as an incomplete type there, and the state name is what the log needs.
inline void LogQueryInWrongState( const char * i_szState )
{
	STRING strLog;
	strLog.Printf( "Dev\t%s OnResponse: a query answer arrived in a state that does not handle it, ignored\r\n",
				   i_szState );
	::Dispatcher::ICONSOLE()->Output( strLog );
}
