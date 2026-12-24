/*
	File:		host/HostConsole.h

	Contains:	The terminal newton was started from, read a line at a time by
				a thread outside the Newton: a Newton task blocked in a read
				would hold the baton and stop the machine.

	Nothing is read until HostConsoleStart, so a newton that never asks
	leaves its standard input alone.
*/

#ifndef __HOSTCONSOLE_H
#define __HOSTCONSOLE_H

// The reader started, if it has not been.
void	HostConsoleStart(void);
// The next line, without its line end: 1, 0 when there is none yet, -1 when
// the input has ended and every line of it has been taken.  A line longer
// than the buffer is cut.
int		HostConsoleReadLine(char* line, long size);

// (host/HostBreakLoop.cpp) The REP's input made the console for the length
// of a break loop.  Called in the newt world once its REP has started.
void	HostInstallBreakLoop(void);

#endif
