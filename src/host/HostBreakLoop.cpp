/*
	File:		host/HostBreakLoop.cpp

	Contains:	The break loop at newton's terminal (HostConsole.h).

	The ROM's REP starts on null translators, which the NTK's nub replaces
	when an inspector connects.  A break loop on the null out translator ends
	at once; the host's is the stdio one, which does not, so with a null in
	translator to go with it breakOnThrows (or BreakLoop()) stopped the
	machine for good.  This in translator reads the terminal instead.  It is
	idle outside a break loop.  An inspector's translators still replace it
	while one is connected (TNTKNub).
*/

#include "HostConsole.h"
#include "REPTranslators.h"
#include "Interpreter.h"
#include "Compiler.h"
#include "Frames.h"
#include "UserTasks.h"

const long	kConsoleLineSize = 4096;


PROTOCOL PHostConsoleInTranslator : public PInTranslator
{
public:
	PROTOCOL_IMPL_HEADER_MACRO(PHostConsoleInTranslator);

	PHostConsoleInTranslator*	New();
	void			Delete();

	long			Init(void* context);
	long			Idle();
	Boolean			FrameAvailable();
	Ref				ProduceFrame(int level);

private:
	Boolean			fHaveLine;
	Boolean			fPrompted;
	Boolean			fExplained;
	char			fLine[kConsoleLineSize];
};

PROTOCOL_IMPL_SOURCE_MACRO(PHostConsoleInTranslator)
PROTOCOL_CLASSINFO(PHostConsoleInTranslator, "PInTranslator", "", 0, 0, nil)

PHostConsoleInTranslator*
PHostConsoleInTranslator::New()
{
	fHaveLine = false;
	fPrompted = false;
	fExplained = false;
	return this;
}

void	PHostConsoleInTranslator::Delete()			{ }
long	PHostConsoleInTranslator::Init(void*)		{ return noErr; }

// In a break loop: the next line looked for, and the newt task put to sleep
// for a moment when there is none, so that the other tasks (the screen's,
// the window's) go on.  With the input at its end nobody can answer, so
// the loop ends.
long
PHostConsoleInTranslator::Idle()
{
	if (gBreakLoopDone == nil || fHaveLine)
		return 0;
	HostConsoleStart();
	if (!fPrompted)
	{
		if (!fExplained)
			gREPout->Print("(Type NewtonScript here: StackTrace() shows the calls, ExitBreakLoop() goes on,\r"
						   " breakOnThrows := nil stops breaking.)\r");
		gREPout->Print("break %d> ", (int) gREPLevel);
		gREPout->Flush();
		fExplained = true;
		fPrompted = true;
	}
	int got = HostConsoleReadLine(fLine, sizeof(fLine));
	if (got > 0)
		fHaveLine = true;
	else if (got < 0)
	{
		gREPout->Print("(no more input)\r");
		fPrompted = false;
		*gBreakLoopDone = true;
	}
	else
		Sleep(20 * kMilliseconds);
	return 0;
}

Boolean
PHostConsoleInTranslator::FrameAvailable()
{
	return fHaveLine;
}

// (the line is taken first: compiling it may throw)
Ref
PHostConsoleInTranslator::ProduceFrame(int /*level*/)
{
	fHaveLine = false;
	fPrompted = false;
	return ParseString(RefVar(MakeString(fLine)));
}


void
HostInstallBreakLoop(void)
{
	PHostConsoleInTranslator::ClassInfo()->Register();
	PInTranslator* console = (PInTranslator*) NewByName("PInTranslator", "PHostConsoleInTranslator");
	if (console == nil)
		return;
	console->Init(nil);
	if (gREPin != nil)
		gREPin->Delete();
	gREPin = console;
}
