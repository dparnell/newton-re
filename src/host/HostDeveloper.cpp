/*
	File:		host/HostDeveloper.cpp

	Contains:	The Developer preferences panel's host side (HostDeveloper.h).
*/

#include <stdio.h>
#include <string.h>
#include "HostDeveloper.h"
#include "HostPasswordForm.h"
#include "Frames.h"
#include "ObjectHeap.h"
#include "Interpreter.h"
#include "Compiler.h"
#include "NativeFunctions.h"
#include "NewtonExceptions.h"
#include "RecogTrace.h"
#ifdef __ANDROID__
#include "HostPenRecord.h"
#endif

extern const char gHostDeveloperSource[];		// HostDeveloper.ns (HostDeveloperSource.cpp, generated)

// where the panel writes the profile ("" : the console)
static char	gReportPath[512] = "";


void
HostDeveloperSetReportFile(const char* storePath)
{
	if (storePath != nil && storePath[0] != 0)
		snprintf(gReportPath, sizeof(gReportPath), "%s.nsprofile.txt", storePath);
	else
		snprintf(gReportPath, sizeof(gReportPath), "newton-nsprofile.txt");
}


// HostDeveloperReportPath() ==> the profile's file, or nil for the console
static Ref
FHostDeveloperReportPath(RefArg /*rcvr*/)
{
	if (gReportPath[0] == 0)
		return NILREF;
	return MakeString(gReportPath);
}


// HostLogHandwriting(on) - the recognisers' traces on or off (RecogTrace.h);
// HostLoggingHandwriting() ==> whether they are.  On Android the pen and what is
// printed are kept in files too while they are on (HostPenRecord.h)
static Ref
FHostLogHandwriting(RefArg /*rcvr*/, RefArg on)
{
#ifdef __ANDROID__
	if (NOTNIL(on))
		HostPenRecordSwitch(true);		// (first, so that the traces' own first line is in the file)
#endif
	RecogTraceSwitch(NOTNIL(on));
#ifdef __ANDROID__
	if (ISNIL(on))
		HostPenRecordSwitch(false);
#endif
	return NILREF;
}

static Ref
FHostLoggingHandwriting(RefArg /*rcvr*/)
{
	return RecogTraceSwitched() ? TRUEREF : NILREF;
}


// HostPasswordForm(open) - a form with a password line opened, or closed:
// nothing written is recorded while any is open (HostPasswordForm.h) ==> how many are
static Ref
FHostPasswordForm(RefArg /*rcvr*/, RefArg open)
{
	if (NOTNIL(open))
		gHostPasswordForms++;
	else if (gHostPasswordForms.load() > 0)
		gHostPasswordForms--;
	return MAKEINT(gHostPasswordForms.load());
}

// HostPasswordFormOpen() ==> whether one is
static Ref
FHostPasswordFormOpen(RefArg /*rcvr*/)
{
	return HostPasswordFormOpen() ? TRUEREF : NILREF;
}


void
HostInstallDeveloper(void)
{
	RefVar functions(gFunctionFrame);
	SetFrameSlot(functions, RefVar(Intern((char*) "HostLogHandwriting")),
				 RefVar(MakeCFunction((void*) FHostLogHandwriting, 1, nil)));
	SetFrameSlot(functions, RefVar(Intern((char*) "HostLoggingHandwriting")),
				 RefVar(MakeCFunction((void*) FHostLoggingHandwriting, 0, nil)));
	SetFrameSlot(functions, RefVar(Intern((char*) "HostPasswordForm")),
				 RefVar(MakeCFunction((void*) FHostPasswordForm, 1, nil)));
	SetFrameSlot(functions, RefVar(Intern((char*) "HostPasswordFormOpen")),
				 RefVar(MakeCFunction((void*) FHostPasswordFormOpen, 0, nil)));
	SetFrameSlot(functions, RefVar(Intern((char*) "HostDeveloperReportPath")),
				 RefVar(MakeCFunction((void*) FHostDeveloperReportPath, 0, nil)));
	newton_try
	{
		RefVar fn(ParseString(RefVar(MakeString(gHostDeveloperSource))));
		RefVar developer(InterpretBlock(fn, RefVar()));
		SetFrameSlot(RefVar(gVarFrame), RefVar(Intern((char*) "HostDeveloper:host")), developer);
		NSSend(developer, RefVar(Intern((char*) "Start")));
	}
	newton_catch_all
	{
		fprintf(stderr, "[host] the Developer preferences panel did not start: %s\n", CurrentException()->name);
	}
	end_try;
}
