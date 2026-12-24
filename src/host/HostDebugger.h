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
*/

#ifndef __HOSTDEBUGGER_H
#define __HOSTDEBUGGER_H

void	HostInstallDebugger(void);		// in the newt world, once its globals are built: the natives, HostDebugger:host; switched on by NEWTON_DEBUGGER=1

#endif	/* __HOSTDEBUGGER_H */
