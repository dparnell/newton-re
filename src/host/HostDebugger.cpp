/*
	File:		host/HostDebugger.cpp

	Contains:	The debugger on the Newton's own screen: its natives
				(HostDebugger.h).
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "HostDebugger.h"
#include "Frames.h"
#include "ObjectHeap.h"
#include "Interpreter.h"
#include "DebugAPI.h"
#include "Compiler.h"
#include "NativeFunctions.h"
#include "REPTranslators.h"
#include "NewtonExceptions.h"
#include "NSErrors.h"
#include "RSSymbols.h"
#include "ROMConstants.h"
#include "Ports.h"
#include "NewtWorld.h"

extern const char gHostDebuggerSource[];		// HostDebugger.ns (HostDebuggerSource.cpp, generated)
extern Ref	FindSlotName(RefArg context, RefArg value);

// the interpreter stopped, and how many of its calls were there when it was
// (above them are the debugger's own); nil when none is
static TInterpreter*	gStopped = nil;
static long				gStoppedCalls = 0;


static inline Ref
Sym(const char* name)
{
	return Intern((char*) name);
}

static Ref
DebuggerFrame(void)
{
	return GetFrameSlotRef(gVarFrame, Sym("HostDebugger:host"));
}


/* -------------------------------------------------------------------------------
	Stopping
------------------------------------------------------------------------------- */

// The debugger's window opened on the interpreter's first `calls` calls,
// and what it was closed with passed to the interpreter (DebugUnwind).
// ==> whether it opened.  One at a time: an error while it is open - the
// debugger's own, or another script's - goes its usual way.
static Boolean
Stop(TInterpreter* interpreter, RefArg exception, long calls)
{
	if (gStopped != nil || interpreter != gInterpreter || calls <= 0)
		return false;
	RefVar debugger(DebuggerFrame());
	if (ISNIL(debugger))
		return false;
	Boolean opened = false;
	RefVar request;
	gStopped = interpreter;
	gStoppedCalls = calls;
	interpreter->DebuggerRoom(true);
	// (a port of its own, as the fork's is: the script may have been drawing,
	// and the window's first drawing would be clipped to its view)
	GrafPort* scriptPort;
	GrafPort port;
	GetPort(&scriptPort);
	GrafPort* worldPort = GetNewtGlobals()->fPort;
	OpenPort(&port);
	newton_try
	{
		request = NSSend(debugger, RefVar(Sym("Stopped")), exception);
		opened = NOTNIL(request);
	}
	newton_catch_all
	{
		fprintf(stderr, "[host] the debugger could not open: %s\n", CurrentException()->name);
		if (gREPout != nil)
			gREPout->ExceptionNotify(CurrentException());
	}
	end_try;
	SetPort(scriptPort);
	ClosePort(&port);
	GetNewtGlobals()->fPort = worldPort;		// (the fork's switch out left this one there)
	interpreter->DebuggerRoom(false);
	gStopped = nil;
	// [action, call, function, implementor, value]
	if (opened && IsArray(request))
		interpreter->DebugUnwind((DebugAction) RINT(GetArraySlotRef(request, 0)), RINT(GetArraySlotRef(request, 1)),
								 RefVar(GetArraySlotRef(request, 2)), RefVar(GetArraySlotRef(request, 3)),
								 RefVar(GetArraySlotRef(request, 4)));
	return opened;
}


// The interpreter's hook: an exception a NewtonScript handler takes is the
// script's own business, unless breakOnThrows asks for every one.
static Boolean
DebugException(TInterpreter* interpreter, Exception* exception, Boolean caught)
{
	if (gStopped != nil || (caught && GetFrameSlotRef(gVarFrame, RSSYMbreakonthrows) == NILREF))
		return false;
	TNSDebugAPI api(interpreter);
	RefVar translated(interpreter->TranslateException(exception));
	if (gREPout != nil)
		gREPout->ExceptionNotify(exception);
	Stop(interpreter, translated, api.NumStackFrames());
	return true;			// (told of it, whether or not the window would open)
}


// Debugger(): the script stopped where it calls this.  Also BreakLoop
// while the debugger is on, so that breakpoints come here.
static Ref
FDebugger(RefArg /*rcvr*/)
{
	TNSDebugAPI api(gInterpreter);
	long calls = api.NumStackFrames();
	// (this call itself left out, when it has a state: SetDebugMode's loop)
	if (calls > 0)
	{
		RefVar fn(api.Function(calls - 1));
		if (NOTNIL(fn) && IsNativeFunction(fn))
			calls--;
	}
	TInterpreter* interpreter = gInterpreter;
	interpreter->DebugUnwind(kDebugGoOn, 0, RefVar(), RefVar(), RefVar());
	if (Stop(interpreter, RefVar(NILREF), calls) && interpreter->fDebugAction != kDebugGoOn)
		ThrowDebugUnwind();
	return NILREF;
}


// HostDebuggerSwitch(on): the errors shown, or not; ==> whether they were.
// The interpreter's slow loop runs meanwhile, which keeps the stack exact.
static Ref
FHostDebuggerSwitch(RefArg /*rcvr*/, RefArg on)
{
	Boolean was = gDebuggerHook != nil;
	Boolean now = NOTNIL(on);
	if (was != now)
	{
		gDebuggerHook = now ? DebugException : nil;
		gAccurateStackTrace = now;
	}
	return MAKEBOOLEAN(was);
}

// HostDebuggerOn() ==> whether they are
static Ref
FHostDebuggerOn(RefArg /*rcvr*/)
{
	return MAKEBOOLEAN(gDebuggerHook != nil);
}


/* -------------------------------------------------------------------------------
	The stopped calls
------------------------------------------------------------------------------- */

static void
CheckCall(long index)
{
	if (gStopped == nil || index < 0 || index >= gStoppedCalls)
		ThrowExFramesWithBadValue(kNSErrOutOfRange, RefVar(MAKEINT(index)));
}


// HostDebugCalls() ==> how many there are (0 the outermost)
static Ref
FHostDebugCalls(RefArg /*rcvr*/)
{
	return MAKEINT(gStopped == nil ? 0 : gStoppedCalls);
}


static Ref
Joined(RefArg a, const char* between, RefArg b)
{
	RefVar parts(AllocateArray(RSSYMarray, 3));
	SetArraySlotRef(parts, 0, a);
	SetArraySlotRef(parts, 1, MakeString(between));
	SetArraySlotRef(parts, 2, b);
	return FFramesStringer(RefVar(NILREF), parts);
}


// A frame by a name a person would know it by: its 'debug or 'title
// string, its appSymbol (its own slots, not a proto's), or the global it is
// in; nil when it has none.
static Ref
ObjectName(RefArg object)
{
	if (!IsFrame(object))
		return NILREF;
	static const char* const kNameSlots[] = { "debug", "appSymbol", "title" };
	for (int i = 0; i < 3; i++)
	{
		RefVar name(GetFrameSlotRef(object, Sym(kNameSlots[i])));
		if ((NOTNIL(name) && IsString(name)) || IsSymbol(name))
			return name;
	}
	RefVar slot(FindSlotName(RefVar(gVarFrame), object));
	return slot;
}


// What the call is in the middle of: the instruction before its pc, by the
// name it works with - "Length", ":Redraw()", "Foo()", "self.x" - or nil.
// The name of a message or a function is the literal pushed just before.
static Ref
WhatNext(RefArg fn, long pc)
{
	if (pc <= 0 || !EQRef(ClassOf(fn), RSSYM_function))
		return NILREF;
	RefVar instructions(GetArraySlotRef(fn, kFunctionInstructionsSlot));
	RefVar literals(GetArraySlotRef(fn, kFunctionLiteralsSlot));
	RefVar name;
	const char* before = "";
	const char* after = "";
	long count = Length(instructions);
	long previousOp = -1, previousB = 0;
	long op = -1, b = 0;
	for (long at = 0; at < pc && at < count; )
	{
		const unsigned char* code = (const unsigned char*) BinaryData(instructions) + at;
		previousOp = op;
		previousB = b;
		op = code[0] >> 3;
		b = code[0] & 7;
		if (b == 7)
		{
			b = (code[1] << 8) | code[2];
			at += 3;
		}
		else
			at += 1;
	}
	switch (op)
	{
	case kBCFreqFunc:
		if (b >= kNumFreqFuncs)
			return NILREF;
		return MakeString(gFreqFuncInfo[b].fName);
	case kBCFindVar:
		name = GetArraySlotRef(literals, b);
		break;
	case kBCFindAndSetVar:
		name = GetArraySlotRef(literals, b);
		after = " := ...";
		break;
	case kBCGetPath:
	case kBCSetPath:
		before = ".";
		if (op == kBCSetPath)
			after = " := ...";
		else if (previousOp == kBCPush)
			name = GetArraySlotRef(literals, previousB);
		break;
	case kBCCall:
	case kBCSend:
	case kBCSendIfDefined:
	case kBCResend:
	case kBCResendIfDefined:
		before = op == kBCCall ? "" : op == kBCSend ? ":" : op == kBCSendIfDefined ? ":?" : op == kBCResend ? "inherited:" : "inherited:?";
		after = "()";
		if (previousOp == kBCPush)
			name = GetArraySlotRef(literals, previousB);
		break;
	case kBCInvoke:
		return MakeString("call ... with");
	default:
		return NILREF;
	}
	if (!IsSymbol(name))
		return NILREF;
	return Joined(RefVar(MakeString(before)), "", RefVar(Joined(name, after, RefVar(MakeString("")))));
}


// HostDebugCall(index) ==> the call: {name, where, pc, builtIn, function,
// receiver, implementor, slot, globalName, direct}, nil for one that had not
// begun.  slot is the function's in its implementor, direct whether a
// message to the receiver finds it there (it was not inherited:), globalName
// the global function's name.
static Ref
FHostDebugCall(RefArg /*rcvr*/, RefArg index)
{
	long i = RINT(index);
	CheckCall(i);
	TNSDebugAPI api(gStopped);
	RefVar fn(api.Function(i));
	if (ISNIL(fn))
		return NILREF;
	RefVar receiver(api.Receiver(i));
	RefVar implementor(api.Implementor(i));
	RefVar call(AllocateFrame());
	RefVar slot, global, name;
	Boolean direct = false;
	if (IsFrame(implementor))
		slot = FindSlotName(implementor, fn);
	if (NOTNIL(slot))
	{
		direct = IsFrame(receiver) && EQRef(FindImplementor(receiver, slot), implementor);
		RefVar owner(ObjectName(implementor));
		if (ISNIL(owner))
			owner = ObjectName(receiver);
		name = ISNIL(owner) ? (Ref) Joined(RefVar(MakeString(":")), "", slot) : (Ref) Joined(owner, ":", slot);
	}
	else
	{
		global = FindSlotName(RefVar(gFunctionFrame), fn);
		if (ISNIL(global) && NOTNIL(Rbuiltinfunctions))
			global = FindSlotName(RefVar(Rbuiltinfunctions), fn);
		if (NOTNIL(global))
			name = Joined(global, "()", RefVar(MakeString("")));
		else
		{
			// (the interpreter's own functions - Length, Clone ... - are
			// called without their names)
			for (long f = 0; f < kNumFreqFuncs && ISNIL(name) && NOTNIL(gFreqFuncs); f++)
				if (f < Length(RefVar(gFreqFuncs)) && EQRef(GetArraySlotRef(RefVar(gFreqFuncs), f), fn))
					name = Joined(RefVar(MakeString(gFreqFuncInfo[f].fName)), "()", RefVar(MakeString("")));
			if (ISNIL(name))
				name = FunctionDebugName(fn);
			if (ISNIL(name) || ISINT((Ref) name))
				name = MakeString("a function");
		}
	}
	SetFrameSlot(call, RSSYMname, name);
	SetFrameSlot(call, RefVar(Sym("builtIn")), RefVar(MAKEBOOLEAN(IsNativeFunction(fn))));
	SetFrameSlot(call, RefVar(Sym("where")), RefVar(IsNativeFunction(fn) ? (Ref) NILREF : WhatNext(fn, api.PC(i))));
	SetFrameSlot(call, RefVar(Sym("pc")), RefVar(MAKEINT(api.PC(i))));
	SetFrameSlot(call, RefVar(Sym("function")), fn);
	SetFrameSlot(call, RSSYMreceiver, receiver);
	SetFrameSlot(call, RSSYMimplementor, implementor);
	SetFrameSlot(call, RefVar(Sym("slot")), slot);
	SetFrameSlot(call, RefVar(Sym("direct")), RefVar(MAKEBOOLEAN(direct)));
	SetFrameSlot(call, RefVar(Sym("globalName")), global);
	// (one whose arguments did not match has no variables: it never ran)
	SetFrameSlot(call, RefVar(Sym("begun")),
				 RefVar(MAKEBOOLEAN(!IsNativeFunction(fn) && ISINT(StateRef(api.StackFrameAt(i)->fStackFrame)))));
	return call;
}


static void
AddVariable(RefArg list, RefArg name, RefArg value, RefArg where, long argument)
{
	RefVar entry(AllocateFrame());
	SetFrameSlot(entry, RSSYMname, name);
	SetFrameSlot(entry, RSSYMvalue, value);
	SetFrameSlot(entry, RefVar(Sym("where")), where);			// for HostDebugSetVariable
	SetFrameSlot(entry, RefVar(Sym("argument")), RefVar(argument < 0 ? (Ref) NILREF : (Ref) MAKEINT(argument)));
	AddArraySlot(list, entry);
}

static void
AddNamedVariable(TNSDebugAPI& api, long index, RefArg list, RefArg name, long argument)
{
	RefVar value;
	Boolean found = false;
	newton_try
	{
		value = api.FindVar(index, name);
		found = true;
	}
	newton_catch_all
	{ }
	end_try;
	if (found)
		AddVariable(list, name, value, name, argument);
}


// HostDebugVariables(index) ==> the call's variables, arguments first:
// [{name, value, where, argument}].  The names are the ones the compiler
// keeps ('dbg1, Compiler.cpp's MakeCodeBlock); a function compiled without
// them has its variables by number.  Those an inner function uses are in
// the call's argFrame, and so are those of the functions around this one.
static Ref
FHostDebugVariables(RefArg /*rcvr*/, RefArg index)
{
	long i = RINT(index);
	CheckCall(i);
	TNSDebugAPI api(gStopped);
	RefVar list(AllocateArray(RSSYMarray, 0));
	RefVar fn(api.Function(i));
	if (ISNIL(fn) || IsNativeFunction(fn) || !ISINT(StateRef(api.StackFrameAt(i)->fStackFrame)))
		return list;
	long numArgs = GetFunctionArgCount(fn);
	if (!EQRef(ClassOf(fn), RSSYM_function))
	{
		// a 1.x function: all of them in its argFrame
		RefVar argFrame(GetArraySlotRef(fn, kFunctionArgFrameSlot));
		RefVar map(ObjClass(OBJ((Ref) argFrame)));
		for (long j = 0; j < Length(argFrame) - 3; j++)
			AddNamedVariable(api, i, list, RefVar(GetTag(map, j + 3, nil)), j < numArgs ? j : -1);
		return list;
	}
	RefVar locals(api.Locals(i));
	RefVar names;
	if (Length(fn) > 5)
		names = GetArraySlotRef(fn, 5);
	if (ISNIL(names) || !IsArray(names) || !EQRef(ClassOf(names), Sym("dbg1")))
		names = NILREF;
	long inFrames = ISNIL(names) ? 0 : (long) RINT(GetArraySlotRef(names, 0));
	RefVar shown(AllocateArray(RSSYMarray, 0));
	for (long j = 0; j < Length(locals); j++)
	{
		RefVar name;
		if (NOTNIL(names) && inFrames + 1 + j < Length(names))
			name = GetArraySlotRef(names, inFrames + 1 + j);
		if (ISINT((Ref) name) && RINT(name) > 0 && RINT(name) <= inFrames)
		{
			// (an argument an inner function uses: the argFrame has it)
			name = GetArraySlotRef(names, RINT(name));
			AddArraySlot(shown, name);
			AddNamedVariable(api, i, list, name, j);
			continue;
		}
		if (!IsSymbol(name))
		{
			if (NOTNIL(names))
				continue;									// (one of the compiler's own)
			char label[32];
			snprintf(label, sizeof(label), j < numArgs ? "argument %ld" : "local %ld", j < numArgs ? j + 1 : j - numArgs + 1);
			name = MakeString(label);
		}
		AddVariable(list, name, RefVar(GetArraySlotRef(locals, j)), RefVar(MAKEINT(j)), j < numArgs ? j : -1);
	}
	for (long j = 1; j <= inFrames; j++)
	{
		RefVar name(GetArraySlotRef(names, j));
		Boolean seen = !IsSymbol(name);
		for (long k = 0; !seen && k < Length(shown); k++)
			seen = EQRef(GetArraySlotRef(shown, k), name);
		if (seen)
			continue;
		AddArraySlot(shown, name);
		AddNamedVariable(api, i, list, name, -1);
	}
	return list;
}


// HostDebugSetVariable(index, variable, value): one of those set.  An
// argument an inner function uses is in two places: the argFrame, and the
// stack, which the call made again takes it from.
static Ref
FHostDebugSetVariable(RefArg /*rcvr*/, RefArg index, RefArg variable, RefArg value)
{
	long i = RINT(index);
	CheckCall(i);
	TNSDebugAPI api(gStopped);
	RefVar where(GetFrameSlotRef(variable, Sym("where")));
	RefVar argument(GetFrameSlotRef(variable, Sym("argument")));
	if (ISINT((Ref) where))
		api.SetVar(i, RINT(where), value);
	else
	{
		api.SetFindVar(i, where, value);
		if (ISINT((Ref) argument) && EQRef(ClassOf(RefVar(api.Function(i))), RSSYM_function))
			api.SetVar(i, RINT(argument), value);
	}
	SetFrameSlot(variable, RSSYMvalue, value);
	return NILREF;
}


// HostDebugSend(receiver, function, arguments): the function called as a
// method of the receiver
static Ref
FHostDebugSend(RefArg /*rcvr*/, RefArg receiver, RefArg fn, RefArg args)
{
	return DoScript(receiver, fn, args);
}

// HostDebugImplementor(receiver, slot) ==> the frame a message finds the
// slot in
static Ref
FHostDebugImplementor(RefArg /*rcvr*/, RefArg receiver, RefArg slot)
{
	return IsFrame(receiver) ? FindImplementor(receiver, slot) : NILREF;
}

// HostDebugArgumentCount(function)
static Ref
FHostDebugArgumentCount(RefArg /*rcvr*/, RefArg fn)
{
	return MAKEINT(GetFunctionArgCount(fn));
}


void
HostInstallDebugger(void)
{
	static const struct { const char* fName; void* fFunction; long fNumArgs; } kNatives[] = {
		{ "Debugger",				(void*) FDebugger, 0 },
		{ "HostDebuggerSwitch",		(void*) FHostDebuggerSwitch, 1 },
		{ "HostDebuggerOn",			(void*) FHostDebuggerOn, 0 },
		{ "HostDebugCalls",			(void*) FHostDebugCalls, 0 },
		{ "HostDebugCall",			(void*) FHostDebugCall, 1 },
		{ "HostDebugVariables",		(void*) FHostDebugVariables, 1 },
		{ "HostDebugSetVariable",	(void*) FHostDebugSetVariable, 3 },
		{ "HostDebugSend",			(void*) FHostDebugSend, 3 },
		{ "HostDebugImplementor",	(void*) FHostDebugImplementor, 2 },
		{ "HostDebugArgumentCount",	(void*) FHostDebugArgumentCount, 1 },
	};
	RefVar functions(gFunctionFrame);
	for (size_t i = 0; i < sizeof(kNatives) / sizeof(kNatives[0]); i++)
		SetFrameSlot(functions, RefVar(Sym(kNatives[i].fName)),
					 RefVar(MakeCFunction(kNatives[i].fFunction, kNatives[i].fNumArgs, nil)));
	newton_try
	{
		RefVar fn(ParseString(RefVar(MakeString(gHostDebuggerSource))));
		SetFrameSlot(RefVar(gVarFrame), RefVar(Sym("HostDebugger:host")), RefVar(InterpretBlock(fn, RefVar())));
		const char* on = getenv("NEWTON_DEBUGGER");
		if (on != nil && *on != 0 && strcmp(on, "0") != 0)
			NSSend(RefVar(DebuggerFrame()), RefVar(Sym("Switch")), RefVar(TRUEREF));
	}
	newton_catch_all
	{
		fprintf(stderr, "[host] the debugger did not start: %s\n", CurrentException()->name);
	}
	end_try;
}
