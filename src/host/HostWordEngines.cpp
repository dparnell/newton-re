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
#include "HostInkReader.h"
#include "ParagraphView.h"		// HostDoubtfulWordArea
#include <stdlib.h>
#include <string.h>
#ifdef __ANDROID__
#include "android/HostBooxReader.h"
#endif
#include "NewtWorld.h"
#include "Unicode.h"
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

static const SWordReader kTestReader = { "Test", "Use the test reader", nil, TestAsk, TestAnswer, nil, false };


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
	if (InkWordReader() == nil)
		SetInkWordReader(HostInkReader());		// (our own, where its files are)
}


// HostWordReaderTitle() ==> the text of the checkbox for the machine's own
// reader, nil where there is none
static Ref
FHostWordReaderTitle(RefArg /*rcvr*/)
{
	return HostWordReader() != nil ? MakeString(HostWordReader()->fTitle) : NILREF;
}


// HostWordsByChoices() ==> who can read the words here (recognition/WordReader.h),
// [{item: "Rosetta", value: 0}, ...]; HostUseWordsBy(value), nil as 0;
// HostWordsBy() ==> the value in force; HostCompareReaders(on), every reader
// shown each word and logged; HostComparingReaders()
static Ref
FHostWordsByChoices(RefArg /*rcvr*/)
{
	const char* names[] = { "Rosetta", "Rosetta + Ink", "Ink Reader", "MyScript" };
	RefVar choices(MakeArray(0));
	for (long by = kWordsByRosetta; by <= kWordsByHost; by++)
	{
		if (!CanReadWordsBy(by))
			continue;
		RefVar choice(AllocateFrame());
		SetFrameSlot(choice, RefVar(Intern((char*) "item")), RefVar(MakeString(names[by])));
		SetFrameSlot(choice, RefVar(Intern((char*) "value")), RefVar(MAKEINT(by)));
		AddArraySlot(choices, choice);
	}
	return choices;
}

static Ref
FHostUseWordsBy(RefArg /*rcvr*/, RefArg by)
{
	UseWordsBy(ISINT(by) ? (long) RINT(by) : (long) kWordsByRosetta);
	return NILREF;
}

static Ref
FHostWordsBy(RefArg /*rcvr*/)
{
	return MAKEINT(WordsBy());
}

static Ref
FHostCompareReaders(RefArg /*rcvr*/, RefArg on)
{
	CompareWordReaders(NOTNIL(on));
	return NILREF;
}

static Ref
FHostComparingReaders(RefArg /*rcvr*/)
{
	return ComparingWordReaders() ? TRUEREF : NILREF;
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

// HostUseSecondThoughts(on): the next word may make the one before it doubtful
static Ref
FHostUseSecondThoughts(RefArg /*rcvr*/, RefArg on)
{
	UseSecondThoughts(NOTNIL(on));
	return NILREF;
}

// HostRescueInk(on): with "Rosetta + Ink", our reader is shown what Rosetta
// leaves as ink too (recognition/WordReader.h)
static Ref
FHostRescueInk(RefArg /*rcvr*/, RefArg on)
{
	RescueInk(NOTNIL(on));
	return NILREF;
}

// HostSecondThought(was, now, word): as if the chooser had had one (a test's)
static Ref
FHostSecondThought(RefArg /*rcvr*/, RefArg was, RefArg now, RefArg word)
{
	char text[3][72];
	const RefVar* given[3] = { &was, &now, &word };
	for (int i = 0; i < 3; i++)
	{
		ConvertFromUnicode(GetCString(*given[i]), text[i], kMacRomanEncoding, 71);
		text[i][71] = 0;
	}
	RememberSecondThought(text[0], text[1], text[2]);
	return NILREF;
}

// HostDoubtfulWord(): the underline of the newest doubtful word ("Suggest for
// the word before"), {left, top, right, bottom} on the screen; else nil
static Ref
FHostDoubtfulWord(RefArg /*rcvr*/)
{
	Rect area;
	if (!HostDoubtfulWordArea(&area))
		return NILREF;
	RefVar frame(AllocateFrame());
	SetFrameSlot(frame, RefVar(Intern((char*) "left")), RefVar(MAKEINT(area.left)));
	SetFrameSlot(frame, RefVar(Intern((char*) "top")), RefVar(MAKEINT(area.top)));
	SetFrameSlot(frame, RefVar(Intern((char*) "right")), RefVar(MAKEINT(area.right)));
	SetFrameSlot(frame, RefVar(Intern((char*) "bottom")), RefVar(MAKEINT(area.bottom)));
	return frame;
}


// HostCanLearnInk() ==> whether our own reader is here, which can learn a
// writer's hand (host/HostInkReader.h); HostLearnInk(on); HostInkLearnt() ==>
// how many words it has learnt from, nil when it is not learning;
// HostForgetInk()
static Ref
FHostCanLearnInk(RefArg /*rcvr*/)
{
	return InkWordReader() != nil && InkWordReader()->fLearn != nil ? TRUEREF : NILREF;
}

static Ref
FHostLearnInk(RefArg /*rcvr*/, RefArg on)
{
	HostInkLearn(NOTNIL(on));
	return NILREF;
}

static Ref
FHostInkLearnt(RefArg /*rcvr*/)
{
	const long words = HostInkWordsLearnt();
	return words >= 0 ? MAKEINT(words) : NILREF;
}

static Ref
FHostForgetInk(RefArg /*rcvr*/)
{
	HostInkForget();
	return NILREF;
}


void
HostInstallWordEngines(void)
{
	FindWordReader();
	static const struct { const char* fName; void* fCode; long fArgs; } kNatives[] = {
		{ "HostWordReaderTitle", (void*) FHostWordReaderTitle, 0 },
		{ "HostWordsByChoices", (void*) FHostWordsByChoices, 0 },
		{ "HostUseWordsBy", (void*) FHostUseWordsBy, 1 },
		{ "HostWordsBy", (void*) FHostWordsBy, 0 },
		{ "HostCompareReaders", (void*) FHostCompareReaders, 1 },
		{ "HostComparingReaders", (void*) FHostComparingReaders, 0 },
		{ "HostWordChooserTitle", (void*) FHostWordChooserTitle, 0 },
		{ "HostUseWordChooser", (void*) FHostUseWordChooser, 1 },
		{ "HostUseSecondThoughts", (void*) FHostUseSecondThoughts, 1 },
		{ "HostRescueInk", (void*) FHostRescueInk, 1 },
		{ "HostSecondThought", (void*) FHostSecondThought, 3 },
		{ "HostDoubtfulWord", (void*) FHostDoubtfulWord, 0 },
		{ "HostCanLearnInk", (void*) FHostCanLearnInk, 0 },
		{ "HostLearnInk", (void*) FHostLearnInk, 1 },
		{ "HostInkLearnt", (void*) FHostInkLearnt, 0 },
		{ "HostForgetInk", (void*) FHostForgetInk, 0 },
		{ "HostWordEngines", (void*) FHostWordEngines, 0 },
	};
	for (const auto& native : kNatives)
		SetFrameSlot(RefVar(gFunctionFrame), RefVar(Intern((char*) native.fName)),
					 RefVar(MakeCFunction(native.fCode, native.fArgs, nil)));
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
