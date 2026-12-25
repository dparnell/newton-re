/*
	File:		recognition/RecogTrace.cpp

	Contains:	HOST ONLY: the recognisers' traces switched on and off
				(RecogTrace.h).  Nothing here is the ROM's.
*/

#include "RecogTrace.h"
#include "host/HostPasswordForm.h"
#include "Recognizer.h"		// gLetterSetSelection
#include "hal/host/Host.h"	// HostMonotonicNanoseconds: the steady clock without <chrono>,
							// whose <locale.h> is intl's Locale.h on a case-insensitive file system
#include <stdio.h>
#include <stdlib.h>

static volatile int	gSwitched = 0;		// the Developer panel's switch: every trace


// each trace's environment variable, read once
static int
FromEnvironment(void)
{
	static int which = -1;
	if (which < 0)
		which = (getenv("NEWTON_TRACE_ROSETTA") != nil ? kTraceRosetta : 0)
			  | (getenv("NEWTON_TRACE_CURSIVE") != nil ? kTraceCursive : 0)
			  | (getenv("NEWTON_TRACE_ARBITER") != nil ? kTraceArbiter : 0)
			  | (getenv("NEWTON_TRACE_INKWORDS") != nil ? kTraceInk : 0);
	return which;
}


Boolean
RecogTracing(int which)
{
	return (gSwitched != 0 || (FromEnvironment() & which) != 0) && !HostPasswordFormOpen();
}


double
RecogTraceMs(void)
{
	return (double) HostMonotonicNanoseconds() / 1e6;
}


void
RecogTraceSwitch(Boolean on)
{
	if ((gSwitched != 0) == (on != 0))
		return;
	gSwitched = on ? 1 : 0;
	fprintf(stderr, "[recog] %.0f ms: handwriting logged %s (letter set %ld: %s)\n", RecogTraceMs(),
			on ? "from now on" : "no longer", gLetterSetSelection,
			gLetterSetSelection == 2 ? "printing, Rosetta" : "cursive, ParaGraph");
}


Boolean
RecogTraceSwitched(void)
{
	return gSwitched != 0;
}
