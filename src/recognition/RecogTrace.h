/*
	File:		recognition/RecogTrace.h

	Contains:	HOST ONLY: whether the recognisers' traces are on - each
				by its environment variable from boot (NEWTON_TRACE_ROSETTA,
				NEWTON_TRACE_CURSIVE, NEWTON_TRACE_ARBITER,
				NEWTON_TRACE_INKWORDS), or all of them
				while the Developer panel's "Log handwriting" is on
				(host/HostDeveloper.ns, docs/host-settings.md) - and the
				clock their lines are stamped with: milliseconds of the
				host's steady clock, which the reMarkable window's pen log
				is reckoned from too ("[rm] the pen log's 0 is the host
				clock's N ms"), so a word read can be put beside its
				strokes (docs/recognition/README.md, "Tracing a session").
*/

#ifndef __RECOGTRACE_H
#define __RECOGTRACE_H

#include "NewtonTypes.h"

enum
{
	kTraceRosetta	= 1,		// what goes down to Rosetta and what comes back
	kTraceCursive	= 2,		// the cursive reader's words, graphs and answers
	kTraceArbiter	= 4,		// each arbitration's units and winners
	kTraceInk		= 8			// ink: each stroke nobody read, and the words they are closed into
};

Boolean	RecogTracing(int which);		// that trace on now (none is while a password's form is open: host/HostPasswordForm.h)
void	RecogTraceSwitch(Boolean on);	// all of them on or off (each environment variable's stays on)
Boolean	RecogTraceSwitched(void);
double	RecogTraceMs(void);				// now, on the host's steady clock

#endif	/* __RECOGTRACE_H */
