/*
	File:		host/HostDebugWeb.h

	Contains:	The debugger's web server (HostDebugger.h, docs/host-debugger.md):
				one page, a stream that tells it when a script stops, and
				the questions the page asks passed to the newt task, which
				answers them while the script waits.

				A thread outside the Newton over hal/host/HostSockets.h's
				polled sockets; built without the Newton include paths.

				What the page may ask includes running NewtonScript, so
				every request but the page itself carries a key made anew
				each time the server starts (in a header of its own, which
				another site's page cannot send), and only this computer is
				listened to unless others are asked for.
*/

#ifndef __HOSTDEBUGWEB_H
#define __HOSTDEBUGWEB_H

enum { kHostDebugWebPort = 8086 };

// what the page is told of the machine
enum
{
	kHostDebugWebRunning = 0,
	kHostDebugWebStopped = 1,		// a script waits for the page
	kHostDebugWebOnScreen = 2		// a script waits for the debugger's window on the Newton
};

// The server started (again): for other computers too, or this one alone;
// on the port (0: any; one that is taken: one of the next few).
bool		HostDebugWebStart(bool others, unsigned short port);
void		HostDebugWebStop(void);
// Its address ("http://192.168.1.5:8086/") and its key; "" while it is off.
const char*	HostDebugWebAddress(void);
const char*	HostDebugWebKey(void);
bool		HostDebugWebForOthers(void);
// How many pages are listening.
int			HostDebugWebPages(void);

void		HostDebugWebSetState(int state);
// The next question, a form ("verb=run&text=..."), into the buffer: false
// when there is none.  Each is to be answered (JSON) before the next is
// taken.
bool		HostDebugWebNext(char* form, long size);
void		HostDebugWebAnswer(const char* json);

#endif
