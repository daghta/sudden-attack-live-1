#pragma once

// A query answer can arrive after the player has moved to a state that never
// asks anything, and the answer is then nobody's. Every OnResponse that used to
// be a bare DEBUG_BREAK now logs and returns instead: a debug break is right for
// a programmer's mistake, not for a race the protocol allows. Ready::OnResponse
// was the one that proved it - exit code 0x80000003 a second after READY killed
// the server and the client reported the connection as lost (run 52932880678).
inline void LogLateQuery( const char * i_szState, IQUERY * i_pQuery )
{
	STRING strLog;
	strLog.Printf( "Dev\t%s OnResponse: query %d arrived in a state that does not handle it, ignored\r\n",
				   i_szState, (int)i_pQuery->GetCode() );
	::Dispatcher::ICONSOLE()->Output( strLog );
}
