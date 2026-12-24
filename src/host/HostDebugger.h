/*
	File:		host/HostDebugger.h

	Contains:	The debugger on the Newton's own screen (HostDebugger.ns,
				docs/host-debugger.md): an error no NewtonScript handler
				takes stops the script where it is and opens a window on it,
				as Smalltalk's and Common Lisp's debuggers do - the calls on
				the stack, their variables, a line of NewtonScript run in
				the call chosen - and the script goes on from there: with
				the error, with a call made again (by the function put in
				its place meanwhile, if one was), with a value returned from
				a call, or not at all.

				The interpreter's side is Interpreter.h's DebuggerHook.  The
				window is a modal dialog, so the ROM's own fork of the newt
				world runs the machine while the script waits, on an
				interpreter of its own; what the natives here look at is the
				stopped one.

				Or in a web browser (HostDebugWeb.h, HostDebugger.html): the
				Newton's screen is left as the script had it, and the newt
				task answers the page's questions while the script waits.
*/

#ifndef __HOSTDEBUGGER_H
#define __HOSTDEBUGGER_H

#include "NewtonTypes.h"

// Before the boot: the debugger on, "screen", or "web[:port]" (a browser on
// this computer) or "lan[:port]" (on any that can reach it).  ==> whether
// the mode is one of them.  NEWTON_DEBUGGER is the same (1: "screen").
Boolean	HostDebuggerSetMode(const char* mode);
void	HostInstallDebugger(void);		// in the newt world, once its globals are built: the natives, HostDebugger:host

#endif	/* __HOSTDEBUGGER_H */
