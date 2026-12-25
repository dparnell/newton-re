/*
	File:		host/HostWordEngines.cpp

	Contains:	The host's handwriting engines offered in the Handwriting
				Recognition slip - HostWordEngines.h.
*/

#include <stdio.h>
#include "HostWordEngines.h"
#include "WordEngines.h"
#include "WordChooser.h"
#include "WordReader.h"
#include "RecogTrace.h"
#include <stdlib.h>
#include <string.h>
#ifdef __ANDROID__
#include "android/HostBooxReader.h"
#endif
#include "NewtWorld.h"
#include "Frames.h"
#include "ObjectHeap.h"
#include "Interpreter.h"
#include "Compiler.h"
#include "NativeFunctions.h"
#include "NewtonExceptions.h"

extern const char gHostWordEnginesSource[];	// HostWordEngines.ns (HostWordEnginesSource.cpp, generated)


// The word reader this host has (recognition/WordReader.h): a Boox's, or
// for the tests one that reads NEWTON_TEST_WORDREADER's word whatever is
// written.
static const char*	gTestWord = nil;

static double gTestAsked = 0;

static bool
TestAsk(const WordReaderPoint*, const long*, long)
{
	gTestAsked = RecogTraceMs();
	return true;
}

static int
TestAnswer(WordReaderAnswer* answer)
{
	if (RecogTraceMs() - gTestAsked < 100)		// (about what the Boox's takes)
		return kWordReaderWaiting;
	answer->fCount = 1;
	snprintf(answer->fWords[0], kWordReaderMaxLength, "%s", gTestWord);
	return kWordReaderAnswered;
}

static const SWordReader kTestReader = { "Test", "Use the test reader", nil, TestAsk, TestAnswer, nil };


static void
FindWordReader(void)
{
	gTestWord = getenv("NEWTON_TEST_WORDREADER");
	if (gTestWord != nil && gTestWord[0] != 0)
		SetHostWordReader(&kTestReader);
#ifdef __ANDROID__
	else if (HostWordReader() == nil)
		SetHostWordReader(HostBooxReader());
#endif
}


// HostWordReaderTitle() ==> the checkbox's text, nil for no reader;
// HostUseWordReader(on)
static Ref
FHostWordReaderTitle(RefArg /*rcvr*/)
{
	return HostWordReader() != nil ? MakeString(HostWordReader()->fTitle) : NILREF;
}

static Ref
FHostUseWordReader(RefArg /*rcvr*/, RefArg on)
{
	UseHostWordReader(NOTNIL(on));
	return NILREF;
}


// HostWordChooserTitle() ==> the checkbox's text, nil without the counts
// (recognition/WordChooser.h); HostUseWordChooser(on)
static Ref
FHostWordChooserTitle(RefArg /*rcvr*/)
{
	return HaveWordChooser() ? MakeString("Choose words that fit") : NILREF;
}

static Ref
FHostUseWordChooser(RefArg /*rcvr*/, RefArg on)
{
	UseWordChooser(NOTNIL(on));
	return NILREF;
}


void
HostInstallWordEngines(void)
{
	FindWordReader();
	SetFrameSlot(RefVar(gFunctionFrame), RefVar(Intern((char*) "HostWordChooserTitle")),
				 RefVar(MakeCFunction((void*) FHostWordChooserTitle, 0, nil)));
	SetFrameSlot(RefVar(gFunctionFrame), RefVar(Intern((char*) "HostUseWordChooser")),
				 RefVar(MakeCFunction((void*) FHostUseWordChooser, 1, nil)));
	SetFrameSlot(RefVar(gFunctionFrame), RefVar(Intern((char*) "HostWordReaderTitle")),
				 RefVar(MakeCFunction((void*) FHostWordReaderTitle, 0, nil)));
	SetFrameSlot(RefVar(gFunctionFrame), RefVar(Intern((char*) "HostUseWordReader")),
				 RefVar(MakeCFunction((void*) FHostUseWordReader, 1, nil)));
	SetFrameSlot(RefVar(gFunctionFrame), RefVar(Intern((char*) "HostWordEngines")),
				 RefVar(MakeCFunction((void*) FHostWordEngines, 0, nil)));
	newton_try
	{
		RefVar fn(ParseString(RefVar(MakeString(gHostWordEnginesSource))));
		RefVar slip(InterpretBlock(fn, RefVar()));
		NSSend(slip, RefVar(Intern((char*) "Start")));
	}
	newton_catch_all
	{
		fprintf(stderr, "[host] the handwriting engines were not added to the Handwriting Recognition slip: %s\n",
				CurrentException()->name);
	}
	end_try;
}
