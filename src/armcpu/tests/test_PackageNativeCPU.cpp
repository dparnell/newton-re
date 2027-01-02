/*
	File:		armcpu/tests/test_PackageNativeCPU.cpp

	Contains:	The package-native fallback (armcpu/PackageNativeCPU.h) run
				over hand-assembled code binaries, from NewtonScript through
				the interpreter's native entry, outside the OS: objects in
				the code binary (a symbol, a string, an array) come back as
				host objects; arguments arrive by reference; a call out
				through the public jump table (Length) is answered on the
				host; an exception thrown out of a host function reaches the
				ARM code's handler with its data, and a ref the ARM code
				throws reaches a NewtonScript handler as the ref; a native
				of another code binary is called from ARM code; SetupSend and
				AllocateFrameWithMap answered; TranslateException over the
				catch clause's Exception; StrEndsWith.
*/

#include "PackageNativeCPU.h"
#include "PackageNatives.h"
#include "Interpreter.h"
#include "Compiler.h"
#include "ObjectHeap.h"
#include "Frames.h"
#include "RSSymbols.h"
#include "ROMImport.h"
#include "memory/host/KernelHeap.h"
#include "ARMWorld.h"
#include "PublicJumpTable.h"
#include <initializer_list>

#include <stdio.h>
#include <string.h>

static int failures = 0;
#define EXPECT(cond) do { if (!(cond)) { failures++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

static Ref
Eval(const char* source)
{
	RefVar fn(ParseString(RefVar(MakeString(source))));
	return InterpretBlock(fn, RefVar(gVarFrame));
}

// a 0x232 function object over the code binary
static Ref
MakeBinaryNative(RefArg code, long numArgs, long offset)
{
	RefVar fn(MakeArray(5));
	SetArraySlotRef(fn, 0, kBinaryNativeFuncClass);
	SetArraySlot(fn, 1, code);
	SetArraySlotRef(fn, 2, MAKEINT(numArgs));
	SetArraySlotRef(fn, 3, NILREF);
	SetArraySlotRef(fn, 4, MAKEINT(offset));
	return fn;
}

static void
Put(RefArg code, unsigned long at, unsigned long word)
{
	unsigned char* p = (unsigned char*) BinaryData(code) + at;
	p[0] = (unsigned char) (word >> 24);
	p[1] = (unsigned char) (word >> 16);
	p[2] = (unsigned char) (word >> 8);
	p[3] = (unsigned char) word;
}

// a BL at `at` to `target`
static void
BL(RefArg code, unsigned long at, unsigned long target)
{
	Put(code, at, 0xeb000000 | (((target - (at + 8)) >> 2) & 0x00ffffff));
}

// a stub at `at`: ldr pc,[pc,#-4]; the public jump table entry
static void
Stub(RefArg code, unsigned long at, unsigned long entry)
{
	Put(code, at, 0xe51ff004);
	Put(code, at + 4, 0x01800000 + entry);
}

/*------------------------------------------------------------------------------
	The public API's runtime and fixed-argument forms, called through their
	public jump table entries as a package's code calls them.
------------------------------------------------------------------------------*/

// an entry's address in the public jump table
static uint32_t
PublicEntry(const char* name)
{
	for (unsigned long i = 0; i < kPublicJumpTableCount; i++)
		if (strcmp(kPublicJumpTable[i].fName, name) == 0)
			return kPublicJumpTable[i].fSlot;
	printf("FAIL: no public entry %s\n", name);
	failures++;
	return 0;
}

static uint32_t
CallEntry(const char* name, std::initializer_list<uint32_t> args)
{
	uint32_t a[16];
	int n = 0;
	for (uint32_t v : args)
		a[n++] = v;
	return ARMCall(PublicEntry(name), a, n);
}

// a constructor or destructor for __vec_new/__vec_delete: notes each object
static uint32_t	gMade[8];
static int		gMadeCount = 0;
static bool
NoteObject(void*, ARMTrapContext& c)
{
	if (gMadeCount < 8)
		gMade[gMadeCount] = c.Arg(0);
	gMadeCount++;
	c.Return(c.Arg(0));
	return true;
}

// the sends, run inside an ARM call (a trap: refs cross by its context), each
// argument a RefStruct in the ARM world made by the public constructor
static int	gSendFailures = 0;
static bool
TrySends(void*, ARMTrapContext& c)
{
	auto var = [&](Ref r) { return CallEntry("__ct__9RefStructFCl", { 0, c.RefToARM((intptr_t) r) }); };
	auto host = [&](uint32_t r) { return (Ref) c.RefToHost(r); };
	RefVar frame(Eval("{sum: func(a, b, c, d, e, f) a + b + c + d + e + f, _proto: {two: func(a, b) a * b}}"));
	uint32_t rcvr = var(frame), sum = var(Intern("sum")), two = var(Intern("two")), none = var(Intern("noSuchMethod"));
	uint32_t n[7];
	for (int i = 1; i <= 6; i++)
		n[i] = var(MAKEINT(i));
	if (host(CallEntry("NSSend__FRC6RefVarN71", { rcvr, sum, n[1], n[2], n[3], n[4], n[5], n[6] })) != MAKEINT(21))
		{ gSendFailures++; printf("FAIL: NSSend of six arguments\n"); }
	if (host(CallEntry("NSSendIfDefined__FRC6RefVarN71", { rcvr, sum, n[6], n[5], n[4], n[3], n[2], n[1] })) != MAKEINT(21))
		{ gSendFailures++; printf("FAIL: NSSendIfDefined of six arguments\n"); }
	if (host(CallEntry("NSSendIfDefined__FRC6RefVarN31", { rcvr, none, n[1], n[2] })) != NILREF)
		{ gSendFailures++; printf("FAIL: NSSendIfDefined of a message not defined\n"); }
	if (host(CallEntry("NSSendProto__FRC6RefVarN31", { rcvr, two, n[3], n[4] })) != MAKEINT(12))
		{ gSendFailures++; printf("FAIL: NSSendProto of two arguments\n"); }
	if (host(CallEntry("NSSendProtoIfDefined__FRC6RefVarN31", { rcvr, none, n[3], n[4] })) != NILREF)
		{ gSendFailures++; printf("FAIL: NSSendProtoIfDefined of a message not defined\n"); }
	RefVar args(MakeArray(2));
	SetArraySlot(args, 0, MAKEINT(5));
	SetArraySlot(args, 1, MAKEINT(6));
	if (host(CallEntry("NSSendProtoWithArgArray__FRC6RefVarN21", { rcvr, two, var(args) })) != MAKEINT(30))
		{ gSendFailures++; printf("FAIL: NSSendProtoWithArgArray\n"); }
	Eval("DefGlobalFn('runtimeSum6, func(a, b, c, d, e, f) a + b + c + d + e + f)");
	if (host(CallEntry("NSCallGlobalFn__FRC6RefVarN61", { var(Intern("runtimeSum6")), n[1], n[2], n[3], n[4], n[5], n[6] })) != MAKEINT(21))
		{ gSendFailures++; printf("FAIL: NSCallGlobalFn of six arguments\n"); }
	c.Return(0);
	return true;
}

static void
TestRuntimeForms(void)
{
	// MinMax and UMinMax: the value kept between the two
	EXPECT(CallEntry("MinMax_noninline__FlN21", { 0, 10, 5 }) == 5);
	EXPECT(CallEntry("MinMax_noninline__FlN21", { 0, (uint32_t) -3, 5 }) == 0);
	EXPECT(CallEntry("UMinMax_noninline__FUlN21", { 0, 0xffffffff, 5 }) == 5);
	// the immediates
	EXPECT(CallEntry("MAKECHAR__Fc", { 0x141 }) == (uint32_t) MAKECHAR('A'));
	EXPECT(CallEntry("MakeChar__FUc", { 'A' }) == (uint32_t) MAKECHAR('A'));
	EXPECT(CallEntry("MAKECHAR__FUs", { 0x20ac }) == (uint32_t) MAKECHAR(0x20ac));
	EXPECT(CallEntry("MAKEIMMED__FUlT1", { 0, 0x5555 }) == (uint32_t) kSymbolClass);
	// the RefArg tests, on RefStructs made by the public constructor
	uint32_t i3 = CallEntry("__ct__9RefStructFCl", { 0, (uint32_t) MAKEINT(3) });
	uint32_t ca = CallEntry("__ct__9RefStructFCl", { 0, (uint32_t) MAKECHAR('A') });
	EXPECT(i3 != 0 && ca != 0);
	EXPECT(CallEntry("IsInt__FRC6RefVar", { i3 }) == 1 && CallEntry("IsInt__FRC6RefVar", { ca }) == 0);
	EXPECT(CallEntry("IsChar__FRC6RefVar", { ca }) == 1 && CallEntry("IsChar__FRC6RefVar", { i3 }) == 0);
	EXPECT(CallEntry("IsPtr__FRC6RefVar", { i3 }) == 0 && CallEntry("IsRealPtr__FRC6RefVar", { i3 }) == 0);
	EXPECT(CallEntry("IsMagicPtr__FRC6RefVar", { ca }) == 0);
	uint32_t copy = CallEntry("__ct__9RefStructFRC9RefStruct", { 0, i3 });
	EXPECT(copy != 0 && CallEntry("IsInt__FRC6RefVar", { copy }) == 1);
	// memory: SetMemory, realloc, errno's address
	uint32_t p = ARMAlloc(8, false);
	CallEntry("SetMemory__FPvlc", { p, 8, 0xab });
	uint8_t b = 0;
	EXPECT(ARMRead8(p + 7, &b) && b == 0xab);
	uint32_t q = CallEntry("realloc", { p, 32 });
	EXPECT(q != 0 && ARMRead8(q + 7, &b) && b == 0xab);
	EXPECT(CallEntry("realloc__FPvUi", { 0, 8 }) != 0);
	uint32_t e = CallEntry("__GetErrNo__Fv", {});
	EXPECT(e != 0 && CallEntry("__GetErrNo__Fv", {}) == e);
	// array new and delete: each object made in order, destroyed last first
	uint32_t note = ARMHostTrap(NoteObject, nil, "NoteObject");
	gMadeCount = 0;
	uint32_t block = CallEntry("__vec_new__FPviT2T1", { 0, 3, 8, note });
	EXPECT(block != 0 && gMadeCount == 3 && gMade[0] == block && gMade[1] == block + 8 && gMade[2] == block + 16);
	gMadeCount = 0;
	CallEntry("__vec_delete__FPviT2T1N22", { block, 3, 8, note, 1 });
	EXPECT(gMadeCount == 3 && gMade[0] == block + 16 && gMade[2] == block);
	// the sends and calls of every arity, from inside an ARM call
	gSendFailures = 0;
	ARMCall(ARMHostTrap(TrySends, nil, "TrySends"), nil, 0);
	failures += gSendFailures;
}

/*------------------------------------------------------------------------------
	The public API the ROM does not call (uncited-categories.tsv's category),
	through the public jump table.
------------------------------------------------------------------------------*/

// a CBufferList of the ARM code's for ComputeCRC: a vtable whose Seek
// (+0x38) and Get (+0x10) slots are `ldr pc,[pc,#-4]` to a host trap
// (the word after each slot), over "123456789"
static uint32_t	gListPosition = 0;
static int		gListSeeks = 0;
static bool
ListSeek(void*, ARMTrapContext& c)
{
	gListSeeks++;
	gListPosition = c.Arg(1);
	c.Return(gListPosition);
	return true;
}
static bool
ListGet(void*, ARMTrapContext& c)
{
	static const char kText[] = "123456789";
	c.Return(gListPosition < 9 ? (uint32_t) (uint8_t) kText[gListPosition++] : (uint32_t) -1);
	return true;
}

// FrameHasSlot and IsSubclass of RefArgs, inside an ARM call (refs cross by
// the trap's context)
static int	gArgFailures = 0;
static bool
TryRefArgForms(void*, ARMTrapContext& c)
{
	auto var = [&](Ref r) { return CallEntry("__ct__9RefStructFCl", { 0, c.RefToARM((intptr_t) r) }); };
	RefVar frame(Eval("{a: 1}"));
	uint32_t f = var(frame), a = var(Intern("a")), b = var(Intern("b"));
	if (CallEntry("FrameHasSlot__FRC6RefVarT1", { f, a }) != 1 || CallEntry("FrameHasSlot__FRC6RefVarT1", { f, b }) != 0)
		{ gArgFailures++; printf("FAIL: FrameHasSlot of RefArgs\n"); }
	uint32_t sub = var(Intern("string.foo")), super = var(Intern("string"));
	if (CallEntry("IsSubclass__FRC6RefVarT1", { sub, super }) != 1 || CallEntry("IsSubclass__FRC6RefVarT1", { super, sub }) != 0)
		{ gArgFailures++; printf("FAIL: IsSubclass of RefArgs\n"); }
	c.Return(0);
	return true;
}

// MakeString of UniChars in the ARM code's memory: one longer than any
// buffer, and an empty one.  refCon is where they are
static const int	kLongText = 3000;
static int			gStringFailures = 0;
static bool
TryMakeString(void* refCon, ARMTrapContext& c)
{
	uint32_t text = *(uint32_t*) refCon;
	RefVar s(c.RefToHost(CallEntry("MakeString__FPCUs", { text })));
	bool same = IsString(s) && Length(s) == (kLongText + 1) * (long) sizeof(UniChar);
	for (int i = 0; same && i < kLongText; i++)
		same = ((UniChar*) BinaryData(s))[i] == 0x2000 + i % 256;
	if (!same || ((UniChar*) BinaryData(s))[kLongText] != 0)
		{ gStringFailures++; printf("FAIL: MakeString of UniChars\n"); }
	RefVar none(c.RefToHost(CallEntry("MakeString__FPCUs", { text + kLongText * 2 })));
	if (!IsString(none) || Length(none) != sizeof(UniChar))
		{ gStringFailures++; printf("FAIL: MakeString of no UniChars\n"); }
	c.Return(0);
	return true;
}

static void
TestPublicAPI(void)
{
	// the bare returns: r0 back as it was given
	static const char* kBare[] =
	{
		"__ct__10TIdleTimerFv", "Init__10TIdleTimerFUl9TimeUnitsN21", "Start__10TIdleTimerFv",
		"Start__10TIdleTimerFP6TUPort", "Stop__10TIdleTimerFv", "Reset__10TIdleTimerFv",
		"Reset__10TIdleTimerFUl9TimeUnits", "Reset__10TIdleTimerFUl9TimeUnitsP6TUPort",
		"ResetIdle__14TAEventHandlerFUl9TimeUnitsP6TUPort", "DoCommand__5TViewFP8TCommand",
		"RealDoCommand__5TViewFP8TCommand",
		"CallService__21TEndpointEventHandlerFUlP14TUAsyncMessageP7TAEventlT3T4T1Uc",
		"CallServiceBlocking__21TEndpointEventHandlerFUlP7TAEventlT2T3T1",
		"GetPrivatePortId__21TEndpointEventHandlerFv", "GetSyncPortId__21TEndpointEventHandlerFv",
	};
	for (const char* n : kBare)
		EXPECT(CallEntry(n, { 0x12340, 5, 6, 7 }) == 0x12340);
	EXPECT(CallEntry("__ct__10TIdleTimerFv", { 0 }) == 0);					// (it does not allocate)
	// placement new; a world state's error
	EXPECT(CallEntry("__nw__FUiPv", { 16, 0x56780 }) == 0x56780);
	uint32_t state = ARMAlloc(0x40, true);
	ARMWrite32(state, (uint32_t) -10021);
	EXPECT(CallEntry("GetError__14TAppWorldStateFv", { state }) == (uint32_t) -10021);
	// RefToUniChar and RCHAR
	uint32_t ch = CallEntry("__ct__9RefStructFCl", { 0, (uint32_t) MAKECHAR(0x20ac) });
	EXPECT(CallEntry("RefToUniChar__FRC6RefVar", { ch }) == 0x20ac);
	EXPECT(CallEntry("RCHAR__Fl", { (uint32_t) MAKECHAR('z') }) == 'z');
	// FrameHasSlot and IsSubclass of RefArgs
	gArgFailures = 0;
	ARMCall(ARMHostTrap(TryRefArgForms, nil, "TryRefArgForms"), nil, 0);
	failures += gArgFailures;
	// MakeString of UniChars
	uint32_t unicode = ARMAlloc((kLongText + 1) * 2, true);
	for (int i = 0; i < kLongText; i++)
	{
		ARMWrite8(unicode + i * 2, 0x20);
		ARMWrite8(unicode + i * 2 + 1, (uint8_t) i);
	}
	gStringFailures = 0;
	ARMCall(ARMHostTrap(TryMakeString, &unicode, "TryMakeString"), nil, 0);
	failures += gStringFailures;
	// memcmp: the bytes' difference, unsigned, past a zero; of none, alike
	uint32_t one = ARMAlloc(8, true), two = ARMAlloc(8, true);
	ARMWrite32(one, 0x41004142);
	ARMWrite32(two, 0x410041c3);
	EXPECT(CallEntry("memcmp", { one, two, 4 }) == (uint32_t) (0x42 - 0xc3) && CallEntry("memcmp", { two, one, 4 }) == 0xc3 - 0x42);
	EXPECT(CallEntry("memcmp", { one, two, 3 }) == 0 && CallEntry("memcmp", { one, two, 0 }) == 0);
	// ROMSoupBounds: the ROM's objects' start and size
	uint32_t bounds = ARMAlloc(8, true), at = 0, size = 0;
	CallEntry("ROMSoupBounds__FPPcT1", { bounds, bounds + 4 });
	EXPECT(ARMRead32(bounds, &at) && at == 0x003afda8 && ARMRead32(bounds + 4, &size) && size == 0x002cfc98);
	// HasDigits over the ARM code's UniChars
	uint32_t word = ARMAlloc(16, true);
	const char* text = "ab7";
	for (int i = 0; i < 3; i++)
		ARMWrite8(word + i * 2 + 1, (uint8_t) text[i]);
	EXPECT(CallEntry("HasDigits__FPUs", { word }) == 1);
	ARMWrite8(word + 5, '/');
	EXPECT(CallEntry("HasDigits__FPUs", { word }) == 0);
	// ComputeCRC over the ARM code's buffer list: from its start
	uint32_t vtable = ARMAlloc(0x40, true), list = ARMAlloc(8, true), crc = ARMAlloc(8, true);
	ARMWrite32(vtable + 0x10, 0xe51ff004);
	ARMWrite32(vtable + 0x14, ARMHostTrap(ListGet, nil, "ListGet"));
	ARMWrite32(vtable + 0x38, 0xe51ff004);
	ARMWrite32(vtable + 0x3c, ARMHostTrap(ListSeek, nil, "ListSeek"));
	ARMWrite32(list, vtable);
	gListPosition = 5;
	gListSeeks = 0;
	CallEntry("ComputeCRC__6TCRC16FR11CBufferList", { crc, list });
	uint32_t value = 0;
	EXPECT(gListSeeks == 1 && ARMRead32(crc + 4, &value) && value == 0xBB3D);
	// TUCTTable over ARM memory: two tasks under keys of one queue
	uint32_t table = ARMAlloc(0x114, true), t1 = ARMAlloc(0x104, true), t2 = ARMAlloc(0x104, true), v = 0;
	CallEntry("Add__9TUCTTableFP5TTaskUl", { table, t1, 0x120 });
	CallEntry("Add__9TUCTTableFP5TTaskUl", { table, t2, 0x12f });
	EXPECT(ARMRead32(table + 0x14 + 0x12 * 8, &v) && v == t1 && ARMRead32(table + 0x14 + 0x12 * 8 + 4, &v) && v == t2);
	EXPECT(ARMRead32(t2 + 0x6c, &v) && v == 0x4000 && ARMRead32(t2 + 0x90, &v) && v == table);
	EXPECT(CallEntry("HeldBy__9TUCTTableFP5TTaskUl", { table, t2, 0x12f }) == 1 && CallEntry("HeldBy__9TUCTTableFP5TTaskUl", { table, t2, 0x120 }) == 0);
	EXPECT(CallEntry("Remove__9TUCTTableFUl", { table, 0x12f }) == t2 && CallEntry("Remove__9TUCTTableFUl", { table, 0x12f }) == 0);
	EXPECT(ARMRead32(t2 + 0x6c, &v) && v == 0 && ARMRead32(t1 + 0x94, &v) && v == 0);
	EXPECT(CallEntry("Remove__9TUCTTableFP5TTask", { table, t1 }) == table);
	EXPECT(ARMRead32(table + 0x14 + 0x12 * 8, &v) && v == 0 && ARMRead32(t1 + 0x6c, &v) && v == 0);
}

int
main()
{
	InitHostStandaloneHeap();
	if (ImportROMObjectsFromFile(NEWTON_OBJECTS) != noErr)
	{
		printf("test_PackageNativeCPU: cannot import %s\n", NEWTON_OBJECTS);
		return 1;
	}
	gObjectHeapSize = 0x100000;
	InitObjects();
	InstallPackageNativeCPU();

	RefVar code(AllocateBinary(RSSYMbinary, 0x310));
	memset(BinaryData(code), 0, 0x310);
	// +0x00: return the string object at +0x40 (a pointer ref: its address + 1)
	Put(code, 0x00, 0xe28f0039);		// add r0,pc,#0x39    (0x08 + 0x39 = 0x41)
	Put(code, 0x04, 0xe1a0f00e);		// mov pc,lr
	// +0x08: return the array at +0x60
	Put(code, 0x08, 0xe28f0051);		// add r0,pc,#0x51    (0x10 + 0x51 = 0x61)
	Put(code, 0x0c, 0xe1a0f00e);
	// +0x10: the first argument's Length, through the public jump table:
	// stmfd sp!,{lr}; ldr r0,[r1]; ldr r0,[r0]; bl stub; mov r0,r0,lsl #2
	// (MAKEINT); ldmfd sp!,{pc}
	Put(code, 0x10, 0xe92d4000);
	Put(code, 0x14, 0xe5910000);		// ldr r0,[r1]       (the RefVar's handle)
	Put(code, 0x18, 0xe5900000);		// ldr r0,[r0]       (its ref)
	Put(code, 0x1c, 0xeb000001);		// bl 0x28 (the stub)
	Put(code, 0x20, 0xe1a00100);		// mov r0,r0,lsl #2
	Put(code, 0x24, 0xe8bd8000);		// ldmfd sp!,{pc}
	Put(code, 0x28, 0xe51ff004);		// the stub: ldr pc,[pc,#-4]
	Put(code, 0x2c, 0x01800978);		//   Length__Fl (public jump table +0x978)
	// (a ref inside an object in the binary is its ARM address: the binary
	//  is at 0x20000000 in the ARM world)
	// +0x40: a string, "hi": header (18 bytes, flags 0x40), the GC's word,
	// its class (the symbol 'string at +0x80), big-endian UniChars
	Put(code, 0x40, 0x00001240);
	Put(code, 0x48, 0x20000081);
	Put(code, 0x4c, 0x00680069);
	Put(code, 0x50, 0x00000000);
	// +0x60: an array [1, 2, 'string]: header (24 bytes, slotted), class nil
	Put(code, 0x60, 0x00001841);
	Put(code, 0x68, 0x00000002);
	Put(code, 0x6c, 0x00000004);
	Put(code, 0x70, 0x00000008);
	Put(code, 0x74, 0x20000081);
	// +0x80: the symbol 'string: header, the GC's word, the symbol class,
	// the hash, the name
	Put(code, 0x80, 0x00001740);
	Put(code, 0x88, 0x00055552);
	memcpy((char*) BinaryData(code) + 0x90, "string", 7);

	// +0xc0: catch what GetArraySlotRef throws and answer its data - a ref
	// exception's data comes into the ARM world as a RefVar
	Put(code, 0xc0, 0xe92d4010);		// stmfd sp!,{r4,lr}
	Put(code, 0xc4, 0xe24dd070);		// sub sp,sp,#0x70     (an ExceptionHandler at sp)
	Put(code, 0xc8, 0xe1a04001);		// mov r4,r1           (the argument's RefVar)
	Put(code, 0xcc, 0xe28d0008);		// add r0,sp,#8        (its jmp_buf)
	Put(code, 0xd0, 0xeb00001a);		// bl setjmp
	Put(code, 0xd4, 0xe3500000);		// cmp r0,#0
	Put(code, 0xd8, 0x1a000007);		// bne caught
	Put(code, 0xdc, 0xe1a0000d);		// mov r0,sp
	Put(code, 0xe0, 0xeb000018);		// bl AddExceptionHandler
	Put(code, 0xe4, 0xe5940000);		// ldr r0,[r4]
	Put(code, 0xe8, 0xe5900000);		// ldr r0,[r0]
	Put(code, 0xec, 0xe3a01000);		// mov r1,#0
	Put(code, 0xf0, 0xeb000016);		// bl GetArraySlotRef  (throws on a non-array)
	Put(code, 0xf4, 0xe3a00002);		// mov r0,#2 (nil: not reached)
	Put(code, 0xf8, 0xea000002);		// b done
	Put(code, 0xfc, 0xe59d0064);		// caught: ldr r0,[sp,#0x64]  (the Exception's data: a RefVar)
	Put(code, 0x100, 0xe5900000);		// ldr r0,[r0]        (a RefStruct: its RefHandle)
	Put(code, 0x104, 0xe5900000);		// ldr r0,[r0]        (the ref)
	Put(code, 0x108, 0xe28dd070);		// done: add sp,sp,#0x70
	Put(code, 0x10c, 0xe8bd8010);		// ldmfd sp!,{r4,pc}
	Put(code, 0x140, 0xe51ff004);		// the stubs
	Put(code, 0x144, 0x01800040);		// setjmp
	Put(code, 0x148, 0xe51ff004);
	Put(code, 0x14c, 0x01801748);		// AddExceptionHandler
	Put(code, 0x150, 0xe51ff004);
	Put(code, 0x154, 0x01800920);		// GetArraySlotRef__FlT1

	// +0x180: throw a ref exception with the argument as its data, for the
	// host to catch
	Put(code, 0x180, 0xe1a00001);		// mov r1,r1 (the argument's RefVar)
	Put(code, 0x184, 0xe28f0034);		// add r0,pc,#0x34     (the name at +0x1c0)
	Put(code, 0x188, 0xea000006);		// b ThrowRefException (the stub at +0x1a8)
	Put(code, 0x1a8, 0xe51ff004);
	Put(code, 0x1ac, 0x01800b28);		// ThrowRefException__FPcRC6RefVar
	memcpy((char*) BinaryData(code) + 0x1c0, "evt.ex.fr.intrp;type.ref.frame", 31);

	// +0x1e0: call the function object in the first argument (a native
	// of another code binary) with the second, through NativeEntry
	Put(code, 0x1e0, 0xe92d4030);		// stmfd sp!,{r4,r5,lr}
	Put(code, 0x1e4, 0xe1a04002);		// mov r4,r2           (the second argument's RefVar)
	Put(code, 0x1e8, 0xe1a00001);		// mov r0,r1           (the first: the function)
	Put(code, 0x1ec, 0xe3a01001);		// mov r1,#1           (one argument)
	Put(code, 0x1f0, 0xe3a02000);		// mov r2,#0           (no closure asked for)
	Put(code, 0x1f4, 0xeb000005);		// bl NativeEntry
	Put(code, 0x1f8, 0xe1a05000);		// mov r5,r0
	Put(code, 0x1fc, 0xe3a00000);		// mov r0,#0           (no receiver)
	Put(code, 0x200, 0xe1a01004);		// mov r1,r4
	Put(code, 0x204, 0xe1a0e00f);		// mov lr,pc
	Put(code, 0x208, 0xe1a0f005);		// mov pc,r5
	Put(code, 0x20c, 0xe8bd8030);		// ldmfd sp!,{r4,r5,pc}
	Put(code, 0x210, 0xe51ff004);
	Put(code, 0x214, 0x01802750);		// NativeEntry__FRC6RefVarlPP9RefHandle
	// +0x220: SetupSend(first argument, second, false, third): the method
	// +0x250: AllocateFrameWithMap(first argument)
	Put(code, 0x220, 0xe92d4000);		// stmfd sp!,{lr}
	Put(code, 0x224, 0xe1a00001);		// mov r0,r1           (the receiver)
	Put(code, 0x228, 0xe1a01002);		// mov r1,r2           (the message)
	Put(code, 0x22c, 0xe3a02000);		// mov r2,#0           (not ifDefined)
	Put(code, 0x230, 0xeb000002);		// bl SetupSend        (r3: the third argument's RefVar, the implementor written into it)
	Put(code, 0x234, 0xe8bd8000);		// ldmfd sp!,{pc}
	Put(code, 0x240, 0xe51ff004);
	Put(code, 0x244, 0x01802748);		// SetupSend__FRC6RefVarT1lR6RefVar
	Put(code, 0x250, 0xe1a00001);		// mov r0,r1           (the map)
	Put(code, 0x254, 0xe51ff004);		// AllocateFrameWithMap, tail-called
	Put(code, 0x258, 0x01800810);		// AllocateFrameWithMap__FRC6RefVar

	// +0x280: the exception frame of what GetArraySlotRef throws, made by
	// TranslateException from the catch clause's CurrentException()
	// +0x2e0: StrEndsWith(first argument, second)
	Put(code, 0x280, 0xe92d4010);		// stmfd sp!,{r4,lr}
	Put(code, 0x284, 0xe24dd070);		// sub sp,sp,#0x70     (an ExceptionHandler at sp)
	Put(code, 0x288, 0xe1a04001);		// mov r4,r1
	Put(code, 0x28c, 0xe28d0008);		// add r0,sp,#8
	Put(code, 0x290, 0xebffffaa);		// bl setjmp
	Put(code, 0x294, 0xe3500000);		// cmp r0,#0
	Put(code, 0x298, 0x1a000005);		// bne caught
	Put(code, 0x29c, 0xe1a0000d);		// mov r0,sp
	Put(code, 0x2a0, 0xebffffa8);		// bl AddExceptionHandler
	Put(code, 0x2a4, 0xe5940000);		// ldr r0,[r4]
	Put(code, 0x2a8, 0xe5900000);		// ldr r0,[r0]
	Put(code, 0x2ac, 0xe3a01000);		// mov r1,#0
	Put(code, 0x2b0, 0xebffffa6);		// bl GetArraySlotRef  (throws)
	Put(code, 0x2b4, 0xe3a00206);		// caught: mov r0,#0x60000000 (the interpreter)
	Put(code, 0x2b8, 0xe28d1060);		// add r1,sp,#0x60     (CurrentException(): the handler's Exception)
	Put(code, 0x2bc, 0xeb000003);		// bl TranslateException
	Put(code, 0x2c0, 0xe28dd070);		// add sp,sp,#0x70
	Put(code, 0x2c4, 0xe8bd8010);		// ldmfd sp!,{r4,pc}
	Put(code, 0x2d0, 0xe51ff004);
	Put(code, 0x2d4, 0x018020dc);		// TranslateException__12TInterpreterFP9Exception
	Put(code, 0x2e0, 0xe92d4000);		// stmfd sp!,{lr}
	Put(code, 0x2e4, 0xe1a00001);		// mov r0,r1
	Put(code, 0x2e8, 0xe1a01002);		// mov r1,r2
	Put(code, 0x2ec, 0xeb000003);		// bl StrEndsWith
	Put(code, 0x2f0, 0xe3500000);		// cmp r0,#0
	Put(code, 0x2f4, 0x13a0001a);		// movne r0,#0x1a      (true)
	Put(code, 0x2f8, 0x03a00002);		// moveq r0,#2         (nil)
	Put(code, 0x2fc, 0xe8bd8000);		// ldmfd sp!,{pc}
	Put(code, 0x300, 0xe51ff004);
	Put(code, 0x304, 0x01800b04);		// StrEndsWith__FRC6RefVarT1

	// the heap, and binaries locked, across calls (a second code binary)
	RefVar heap(AllocateBinary(RSSYMbinary, 0x200));
	memset(BinaryData(heap), 0, 0x200);
	// +0x00 keep(x): p := new(8); *p := x; answers p's low bits as an integer
	Put(heap, 0x00, 0xe92d4010);		// stmfd sp!,{r4,lr}
	Put(heap, 0x04, 0xe5914000);		// ldr r4,[r1]
	Put(heap, 0x08, 0xe5944000);		// ldr r4,[r4]         (x, a ref)
	Put(heap, 0x0c, 0xe3a00008);		// mov r0,#8
	BL(heap, 0x10, 0x100);				// bl operator new
	Put(heap, 0x14, 0xe5804000);		// str r4,[r0]
	Put(heap, 0x18, 0xe3c0020f);		// bic r0,r0,#0xf0000000
	Put(heap, 0x1c, 0xe1a00100);		// mov r0,r0,lsl #2   (MAKEINT)
	Put(heap, 0x20, 0xe8bd8010);		// ldmfd sp!,{r4,pc}
	// +0x30 fetch(i): p := 0x80000000 | i; answers *p, deleting p
	Put(heap, 0x30, 0xe92d4010);		// stmfd sp!,{r4,lr}
	Put(heap, 0x34, 0xe5910000);		// ldr r0,[r1]
	Put(heap, 0x38, 0xe5900000);		// ldr r0,[r0]
	Put(heap, 0x3c, 0xe1a00140);		// mov r0,r0,asr #2
	Put(heap, 0x40, 0xe3800102);		// orr r0,r0,#0x80000000
	Put(heap, 0x44, 0xe5904000);		// ldr r4,[r0]
	BL(heap, 0x48, 0x108);				// bl operator delete
	Put(heap, 0x4c, 0xe1a00004);		// mov r0,r4
	Put(heap, 0x50, 0xe8bd8010);		// ldmfd sp!,{r4,pc}
	// +0x60 lock(b): LockedBinaryPtr(b) >> 4, as an integer
	Put(heap, 0x60, 0xe92d4000);		// stmfd sp!,{lr}
	Put(heap, 0x64, 0xe1a00001);		// mov r0,r1
	BL(heap, 0x68, 0x110);				// bl LockedBinaryPtr
	Put(heap, 0x6c, 0xe1a00220);		// mov r0,r0,lsr #4
	Put(heap, 0x70, 0xe1a00100);		// mov r0,r0,lsl #2
	Put(heap, 0x74, 0xe8bd8000);		// ldmfd sp!,{pc}
	// +0x80 peek(i): the byte at (i << 4) + 1
	Put(heap, 0x80, 0xe5910000);		// ldr r0,[r1]
	Put(heap, 0x84, 0xe5900000);		// ldr r0,[r0]
	Put(heap, 0x88, 0xe1a00140);		// mov r0,r0,asr #2
	Put(heap, 0x8c, 0xe1a00200);		// mov r0,r0,lsl #4
	Put(heap, 0x90, 0xe5d00001);		// ldrb r0,[r0,#1]
	Put(heap, 0x94, 0xe1a00100);		// mov r0,r0,lsl #2
	Put(heap, 0x98, 0xe1a0f00e);		// mov pc,lr
	// +0xa0 unlock(b): UnlockRefArg(b)
	Put(heap, 0xa0, 0xe1a00001);		// mov r0,r1
	Stub(heap, 0xa4, 0x2b54);			// UnlockRefArg__FRC6RefVar, tail-called
	// +0xc0 format(n): buf := malloc(16); sprintf(buf, "%3u", n); MakeString(buf), buf freed
	Put(heap, 0xc0, 0xe92d4030);		// stmfd sp!,{r4,r5,lr}
	Put(heap, 0xc4, 0xe5914000);		// ldr r4,[r1]
	Put(heap, 0xc8, 0xe5944000);		// ldr r4,[r4]
	Put(heap, 0xcc, 0xe1a04144);		// mov r4,r4,asr #2
	Put(heap, 0xd0, 0xe3a00010);		// mov r0,#16
	BL(heap, 0xd4, 0x118);				// bl malloc
	Put(heap, 0xd8, 0xe1a05000);		// mov r5,r0
	Put(heap, 0xdc, 0xe1a02004);		// mov r2,r4
	Put(heap, 0xe0, 0xe28f10b8);		// add r1,pc,#0xb8     (0xe8 + 0xb8: "%3u" at +0x1a0)
	BL(heap, 0xe4, 0x120);				// bl sprintf
	Put(heap, 0xe8, 0xe1a00005);		// mov r0,r5
	BL(heap, 0xec, 0x128);				// bl MakeString
	Put(heap, 0xf0, 0xe1a04000);		// mov r4,r0
	Put(heap, 0xf4, 0xe1a00005);		// mov r0,r5
	BL(heap, 0xf8, 0x130);				// bl free
	Stub(heap, 0x100, 0x0e04);			// __nw__FUi
	Stub(heap, 0x108, 0x0dac);			// __dl__FPv
	Stub(heap, 0x110, 0x29bc);			// LockedBinaryPtr__FRC6RefVar
	Stub(heap, 0x118, 0x1234);			// malloc
	Stub(heap, 0x120, 0x0160);			// sprintf
	Stub(heap, 0x128, 0x099c);			// MakeString__FPCc
	Stub(heap, 0x130, 0x1024);			// free
	memcpy((char*) BinaryData(heap) + 0x1a0, "%3u", 4);
	// (the tail of format lies past the stubs)
	Put(heap, 0xfc, 0xea000010);		// b +0x144
	Put(heap, 0x144, 0xe1a00004);		// mov r0,r4
	Put(heap, 0x148, 0xe8bd8030);		// ldmfd sp!,{r4,r5,pc}
	// +0x160 firstWord(b): the first word of a binary's bytes (>> 4, as an
	// integer), read through BinaryData - big-endian, as the bytes lie
	Put(heap, 0x160, 0xe92d4000);		// stmfd sp!,{lr}
	Put(heap, 0x164, 0xe5910000);		// ldr r0,[r1]
	Put(heap, 0x168, 0xe5900000);		// ldr r0,[r0]
	BL(heap, 0x16c, 0x180);				// bl BinaryData
	Put(heap, 0x170, 0xe5900000);		// ldr r0,[r0]
	Put(heap, 0x174, 0xe1a00220);		// mov r0,r0,lsr #4
	Put(heap, 0x178, 0xe1a00100);		// mov r0,r0,lsl #2
	Put(heap, 0x17c, 0xe8bd8000);		// ldmfd sp!,{pc}
	Stub(heap, 0x180, 0x0828);			// BinaryData__Fl

	// another code binary: +0x00 answers its argument plus one
	RefVar other(AllocateBinary(RSSYMbinary, 0x10));
	Put(other, 0x00, 0xe5910000);		// ldr r0,[r1]
	Put(other, 0x04, 0xe5900000);		// ldr r0,[r0]
	Put(other, 0x08, 0xe2800004);		// add r0,r0,#4       (an integer ref plus one)
	Put(other, 0x0c, 0xe1a0f00e);		// mov pc,lr

	SetFrameSlot(RefVar(gVarFrame), RefVar(Intern((char*) "nativeString")), RefVar(MakeBinaryNative(code, 0, 0x00)));
	SetFrameSlot(RefVar(gVarFrame), RefVar(Intern((char*) "nativeArray")), RefVar(MakeBinaryNative(code, 0, 0x08)));
	SetFrameSlot(RefVar(gVarFrame), RefVar(Intern((char*) "nativeLength")), RefVar(MakeBinaryNative(code, 1, 0x10)));
	SetFrameSlot(RefVar(gVarFrame), RefVar(Intern((char*) "nativeCatch")), RefVar(MakeBinaryNative(code, 1, 0xc0)));
	SetFrameSlot(RefVar(gVarFrame), RefVar(Intern((char*) "nativeThrow")), RefVar(MakeBinaryNative(code, 1, 0x180)));
	SetFrameSlot(RefVar(gVarFrame), RefVar(Intern((char*) "nativeCallOther")), RefVar(MakeBinaryNative(code, 2, 0x1e0)));
	SetFrameSlot(RefVar(gVarFrame), RefVar(Intern((char*) "nativeSetupSend")), RefVar(MakeBinaryNative(code, 3, 0x220)));
	SetFrameSlot(RefVar(gVarFrame), RefVar(Intern((char*) "nativeFrameWithMap")), RefVar(MakeBinaryNative(code, 1, 0x250)));
	SetFrameSlot(RefVar(gVarFrame), RefVar(Intern((char*) "nativeTranslate")), RefVar(MakeBinaryNative(code, 1, 0x280)));
	SetFrameSlot(RefVar(gVarFrame), RefVar(Intern((char*) "nativeEndsWith")), RefVar(MakeBinaryNative(code, 2, 0x2e0)));
	SetFrameSlot(RefVar(gVarFrame), RefVar(Intern((char*) "otherPlusOne")), RefVar(MakeBinaryNative(other, 1, 0x00)));

	SetFrameSlot(RefVar(gVarFrame), RefVar(Intern((char*) "heapKeep")), RefVar(MakeBinaryNative(heap, 1, 0x00)));
	SetFrameSlot(RefVar(gVarFrame), RefVar(Intern((char*) "heapFetch")), RefVar(MakeBinaryNative(heap, 1, 0x30)));
	SetFrameSlot(RefVar(gVarFrame), RefVar(Intern((char*) "binLock")), RefVar(MakeBinaryNative(heap, 1, 0x60)));
	SetFrameSlot(RefVar(gVarFrame), RefVar(Intern((char*) "binPeek")), RefVar(MakeBinaryNative(heap, 1, 0x80)));
	SetFrameSlot(RefVar(gVarFrame), RefVar(Intern((char*) "binUnlock")), RefVar(MakeBinaryNative(heap, 1, 0xa0)));
	SetFrameSlot(RefVar(gVarFrame), RefVar(Intern((char*) "format3u")), RefVar(MakeBinaryNative(heap, 1, 0xc0)));
	SetFrameSlot(RefVar(gVarFrame), RefVar(Intern((char*) "firstWord")), RefVar(MakeBinaryNative(heap, 1, 0x160)));

	// a string in the code binary: its UniChars in the host's order, of class 'string
	RefVar s(Eval("call nativeString with ()"));
	EXPECT(IsString(s));
	EXPECT(Length(s) == 6 && ((UniChar*) BinaryData(s))[0] == 'h' && ((UniChar*) BinaryData(s))[1] == 'i');
	// an array: its slots translated, the symbol interned
	RefVar a(Eval("call nativeArray with ()"));
	EXPECT(IsArray(a) && Length(a) == 3);
	EXPECT(RINT(GetArraySlotRef(a, 0)) == 1 && RINT(GetArraySlotRef(a, 1)) == 2);
	EXPECT(EQRef(GetArraySlotRef(a, 2), RSSYMstring));
	// the same object each time within a call; a new one each call
	EXPECT(!EQRef(a, Eval("call nativeArray with ()")));
	// an argument by reference, and a call out: Length([1, 2, 3, 4, 5])
	EXPECT(RINT(Eval("call nativeLength with ([1, 2, 3, 4, 5])")) == 5);
	EXPECT(RINT(Eval("call nativeLength with (\"abc\")")) == 8);		// (bytes: three UniChars and the nul)
	// a host exception's data: the frame of the bad value, {errorCode, value}
	RefVar caught(Eval("call nativeCatch with (42)"));
	EXPECT(IsFrame(caught));
	if (IsFrame(caught))
	{
		EXPECT(RINT(GetFrameSlot(caught, RefVar(Intern((char*) "errorCode")))) == kNSErrObjectPointerOfNonPtr);		// (42 is no pointer)
		EXPECT(RINT(GetFrameSlot(caught, RefVar(Intern((char*) "value")))) == 42);
	}
	// an ARM throw's data out to the host: the ref comes back as the ref
	RefVar thrown(Eval("try call nativeThrow with ({a: 7}) onexception |evt.ex| do CurrentException().data.a"));
	EXPECT(RINT(thrown) == 7);
	// a native of another code binary, called from ARM code
	EXPECT(RINT(Eval("call nativeCallOther with (otherPlusOne, 41)")) == 42);
	// the interpreter's send set up from ARM code: the method, found in the proto
	EXPECT(RINT(Eval("begin local p := {m: func() 5}; local f := call nativeSetupSend with ({_proto: p}, 'm, nil); call f with () end")) == 5);
	// a frame made on another's map
	{
		RefVar model(Eval("{a: 1, b: 2}"));
		RefVar map(SharedFrameMap(model));
		const RefVar* args[1] = { &map };
		RefVar made(RunPackageNativeOnCPU(code, 0x250, RefVar(NILREF), 1, args));
		EXPECT(IsFrame(made) && Length(made) == 2 && EQRef(SharedFrameMap(made), map));
	}
	EXPECT(PackageNativeCPUAnswers("SetLexScope__FRC6RefVarN31"));
	// the exception frame, as a NewtonScript handler would see it
	EXPECT(RINT(Eval("call nativeTranslate with (42).data.value")) == 42);
	EXPECT(EQRef(Eval("call nativeTranslate with (42).name"), Intern((char*) "evt.ex.fr;type.ref.frame")));
	EXPECT(EQRef(Eval("call nativeEndsWith with (\"Mahjongg\", \"jongg\")"), TRUEREF));
	EXPECT(ISNIL(Eval("call nativeEndsWith with (\"Mahjongg\", \"Mah\")")));
	EXPECT(PackageNativeCPUAnswers("Length__Fl") && PackageNativeCPUEntryCount() > 50);

	// operator new's block outlives the call that made it: kept on one
	// call, read (and deleted) on the next; two at once are two blocks
	{
		RefVar k1(Eval("call heapKeep with (1234)"));
		RefVar k2(Eval("call heapKeep with (-5)"));
		EXPECT(ISINT(k1) && ISINT(k2) && !EQRef(k1, k2));
		SetFrameSlot(RefVar(gVarFrame), RefVar(Intern((char*) "k1")), k1);
		SetFrameSlot(RefVar(gVarFrame), RefVar(Intern((char*) "k2")), k2);
		EXPECT(RINT(Eval("call heapFetch with (k2)")) == -5);
		EXPECT(RINT(Eval("call heapFetch with (k1)")) == 1234);
		// (both given back and run together: the next block is the first again)
		EXPECT(EQRef(Eval("call heapKeep with (9)"), k1));
		EXPECT(RINT(Eval("call heapFetch with (k1)")) == 9);
	}
	// a binary locked by LockedBinaryPtr is seen through the same address on
	// later calls, until UnlockRefArg; then the address is no longer there
	{
		RefVar bin(AllocateBinary(RSSYMbinary, 4));
		memcpy(BinaryData(bin), "*0@", 4);
		SetFrameSlot(RefVar(gVarFrame), RefVar(Intern((char*) "lockedBin")), bin);
		RefVar where(Eval("call binLock with (lockedBin)"));
		SetFrameSlot(RefVar(gVarFrame), RefVar(Intern((char*) "lockedAt")), where);
		EXPECT(RINT(Eval("call binPeek with (lockedAt)")) == 0x2a);
		((unsigned char*) BinaryData(bin))[1] = 0x55;		// (the bytes themselves, not a copy)
		EXPECT(RINT(Eval("call binPeek with (lockedAt)")) == 0x55);
		Eval("call binUnlock with (lockedBin)");
		EXPECT(ISNIL(Eval("try call binPeek with (lockedAt) onexception |evt.ex| do nil")));
	}
	// a binary's bytes as they lie: its first word big-endian (NetHopper's
	// GIF reader keeps its LZW tables in binaries, written a halfword at a
	// time and read a byte at a time)
	{
		RefVar bin(AllocateBinary(RSSYMbinary, 4));
		memcpy(BinaryData(bin), "", 4);
		SetFrameSlot(RefVar(gVarFrame), RefVar(Intern((char*) "wordBin")), bin);
		EXPECT(RINT(Eval("call firstWord with (wordBin)")) == 0x0102030);
	}
	// a string, a real: the host keeps them in its own order, the ARM code
	// sees a MessagePad's bytes (frames/HostOrder.h) - "AB" is 0x00410042,
	// 1.5 starts 0x3ff80000
	EXPECT(RINT(Eval("call firstWord with (\"AB\")")) == 0x0041004);
	EXPECT(RINT(Eval("call firstWord with (1.5)")) == 0x3ff8000);
	// malloc, sprintf's "%3u", MakeString and free
	{
		RefVar f(Eval("call format3u with (7)"));
		EXPECT(IsString(f) && Length(f) == 8 && ((UniChar*) BinaryData(f))[2] == '7' && ((UniChar*) BinaryData(f))[0] == ' ');
	}

	// every ROM entry the fixtures' native code reaches (gluetable.py --package
	// over inetenbl, modmsup, Mahjongg, newthack and nethopper) that the host has a
	// function for; not answered, for want of one: Debugger, GetGlobals (a
	// host pointer), PublicFiller_236
	static const char* kReached[] =
	{
		"EnableFramesFunctionProfiling__FUc",
		"AddArraySlot__FRC6RefVarT1", "AddExceptionHandler", "AllocateArray__FRC6RefVarl",
		"AllocateBinary__FRC6RefVarl", "AllocateFrameWithMap__FRC6RefVar", "AllocateFrame__Fv",
		"AllocateRefHandle__Fl", "ArrayMunger__FRC6RefVarlT2T1N22", "ArrayPosition__FRC6RefVarT1lT1",
		"BinaryData__Fl", "BinaryMunger__FRC6RefVarlT2T1N22", "Call__12TInterpreterFRC6RefVarl",
		"ClassOf__FRC6RefVar", "ClearRefHandles__Fv", "Clone__FRC6RefVar",
		"CoerceToDouble__FRC6RefVar", "CompareStringNoCase__FPUsT1", "ConvertFromUnicode__FPCUsPvlT3",
		"ConvertToUnicode__FPCvPUslT3", "DecrementCurrentStackPos__Fv", "DeepClone__FRC6RefVar",
		"DisposeRefHandle__FP9RefHandle", "DisposeStackStateBlock__FP10StackState", "EQRef__FlT1",
		"EnsureInternal__FRC6RefVar", "ExitHandler", "FAdd",
		"FAref", "FDivide", "FEqual",
		"FGreaterOrEqual", "FGreaterThan", "FLessOrEqual",
		"FLessThan", "FMultiply", "FNegate",
		"FNewIterator", "FSetAref", "FSubtract",
		"FUnorderedLessOrGreater", "FindImplementor__FRC6RefVarT1", "FindProtoImplementor__FRC6RefVarT1",
		"ForEachLoopDone__FRC6RefVar", "ForEachLoopNext__FRC6RefVar", "ForEachLoopReset__FRC6RefVarT1",
		"FrameHasPath__FRC6RefVarT1", "FrameHasSlotRef__FlT1", "GetArraySlotRef__FlT1",
		"GetFramePath__FRC6RefVarT1", "GetFrameSlotRef__FlT1", "GetGFunctionFrame__Fv",
		"GetGInterpreter__Fv", "GetImplementor__12TInterpreterFv", "GetProtoVariable__FRC6RefVarT1Pl",
		"GetReceiver__12TInterpreterFv", "GetStackStateBlock__Fv", "GetVariable__FRC6RefVarT1Pli",
		"ISREAL__Fl", "IncrementCurrentStackPos__Fv", "Intern__FPc",
		"IsInstance__FRC6RefVarT1", "IsSend__12TInterpreterFv", "IsString__FRC6RefVar",
		"IsSubclassRef__FlT1", "IsSymbol__Fl", "Length__Fl",
		"LockRef__Fl", "LowercaseText__FPUsl", "MAKEBOOLEAN__Fi",
		"MakeString__FPCc", "NativeEntry__FRC6RefVarlPP9RefHandle", "NextHandler",
		"ObjectFlags__Fl", "PopValue__12TInterpreterFv", "PrintObject__FRC6RefVarUl",
		"PushValue__12TInterpreterFRC6RefVar", "RCHAR__Fl", "RemoveSlot__FRC6RefVarT1",
		"ReplaceObjectRef__FlT1", "ResetStackStateBlock__FP10StackState", "Run__12TInterpreterFv",
		"Send__12TInterpreterFRC6RefVarN21l", "SetArraySlotRef__FlN21", "SetCallEnv__12TInterpreterFv",
		"SetClass__FRC6RefVarT1", "SetFramePath__FRC6RefVarN21", "SetFrameSlot__FRC6RefVarN21",
		"SetLength__FRC6RefVarl", "SetLexScope__FRC6RefVarN31", "SetSendEnv__12TInterpreterFRC6RefVarT1",
		"SetVariableOrGlobal__FRC6RefVarN21iT4", "SetupResend__FRC6RefVarlR6RefVar", "SetupSend__FRC6RefVarT1lR6RefVar",
		"Slots__Fl", "SortArray__FRC6RefVarN21", "StrBeginsWith__FRC6RefVarT1",
		"StrCapitalizeWords__FRC6RefVar", "StrCapitalize__FRC6RefVar", "StrDowncase__FRC6RefVar",
		"StrEndsWith__FRC6RefVarT1", "StrMunger__FRC6RefVarlT2T1N22", "StrPosition__FRC6RefVarT1l",
		"StrReplace__FRC6RefVarN21l", "StrUpcase__FRC6RefVar", "Subexception",
		"Substring__FRC6RefVarlT2", "Throw", "ThrowRefException__FPcRC6RefVar",
		"TotalClone__FRC6RefVar", "TranslateException__12TInterpreterFP9Exception", "TrimString__FRC6RefVar",
		"UnlockRef__Fl", "UppercaseText__FPUsl", "_RCHARError__Fl",
		"_RINTError__Fl", "__rt_sdiv", "__rt_sdiv10",
		"free", "longjmp", "malloc",
		"memcpy", "setjmp", "strlen",
		// and NetHopper 3.2's Newton C++ Tools code (its BinCFunctions)
		"DisposPtr", "GetFrameSlot__FRC6RefVarT1", "Length__FRC6RefVar",
		"LockedBinaryPtr__FRC6RefVar", "MakeBoolean__Fi", "MakeInt__Fl",
		"MakeSymbol__FPc", "NSCallGlobalFn__FRC6RefVarN21", "NSCallGlobalFn__FRC6RefVarT1",
		"NewPtrClear", "RefToInt__FRC6RefVar", "SetArraySlot__FRC6RefVarlT1",
		"SetVariable__FRC6RefVarN21", "UnlockRefArg__FRC6RefVar", "Ustrlen",
		"Ustrncat", "__as__6RefVarFCl", "__as__9RefStructFCl",
		"__as__9RefStructFRC6RefVar", "__ct__6RefVarFCl", "__ct__9RefStructFv",
		"__dl__FPv", "__dt__6RefVarFv", "__dt__9RefStructFv",
		"__nw__FUi", "__opl__6RefVarCFv", "__opl__9RefStructCFv",
		"atoi", "atol", "sprintf", "strcat", "strchr", "strcmp", "strncat",
		"strncmp", "strncpy", "strpbrk", "strstr", "strtok",
		// and NTox 1.9's, the library the web browser Courier reads pages with
		"MakeString__FPCUs", "memcmp",
		// the public API's runtime and fixed-argument forms (answered for any
		// package's code: none of the fixtures' reaches them)
		"NSSend__FRC6RefVarN21", "NSSend__FRC6RefVarN61", "NSSend__FRC6RefVarN71",
		"NSSendWithArgArray__FRC6RefVarN21", "NSSendProto__FRC6RefVarT1", "NSSendProto__FRC6RefVarN21",
		"NSSendProto__FRC6RefVarN31", "NSSendProto__FRC6RefVarN41", "NSSendProto__FRC6RefVarN51",
		"NSSendProto__FRC6RefVarN61", "NSSendProto__FRC6RefVarN71", "NSSendProtoWithArgArray__FRC6RefVarN21",
		"NSSendIfDefined__FRC6RefVarT1", "NSSendIfDefined__FRC6RefVarN21", "NSSendIfDefined__FRC6RefVarN31",
		"NSSendIfDefined__FRC6RefVarN41", "NSSendIfDefined__FRC6RefVarN51", "NSSendIfDefined__FRC6RefVarN61",
		"NSSendIfDefined__FRC6RefVarN71", "NSSendIfDefinedWithArgArray__FRC6RefVarN21",
		"NSSendProtoIfDefined__FRC6RefVarT1", "NSSendProtoIfDefined__FRC6RefVarN21",
		"NSSendProtoIfDefined__FRC6RefVarN31", "NSSendProtoIfDefined__FRC6RefVarN41",
		"NSSendProtoIfDefined__FRC6RefVarN51", "NSSendProtoIfDefined__FRC6RefVarN61",
		"NSSendProtoIfDefined__FRC6RefVarN71", "NSSendProtoIfDefinedWithArgArray__FRC6RefVarN21",
		"NSCallGlobalFn__FRC6RefVarN41", "NSCallGlobalFn__FRC6RefVarN51", "NSCallGlobalFn__FRC6RefVarN61",
		"NSCallGlobalFnWithArgArray__FRC6RefVarT1", "NSSendRootMessage__FRC6RefVar",
		"NSSendRootMessage__FRC6RefVarT1", "NSSendRootMessage__FRC6RefVarN21", "NSSendRootMessage__FRC6RefVarN31",
		"NSSendRootMessage__FRC6RefVarN41", "NSSendRootMessage__FRC6RefVarN51", "NSSendRootMessage__FRC6RefVarN61",
		"NSSendRootMessageWithArgArray__FRC6RefVarT1", "IsInt__FRC6RefVar", "IsChar__FRC6RefVar",
		"IsPtr__FRC6RefVar", "IsMagicPtr__FRC6RefVar", "IsRealPtr__FRC6RefVar", "ReplaceObject__FRC6RefVarT1",
		"MAKEIMMED__FUlT1", "MAKECHAR__Fc", "MAKECHAR__FUs", "MakeChar__FUc", "SymbolHash__Fl",
		"MinMax_noninline__FlN21", "UMinMax_noninline__FUlN21", "SetMemory__FPvlc", "realloc", "realloc__FPvUi",
		"__GetErrNo__Fv", "__vec_new__FPviT2T1", "__vec_delete__FPviT2T1N22", "__ct__6RefVarFRC6RefVar",
		"__ct__9RefStructFCl", "__ct__9RefStructFRC6RefVar", "__ct__9RefStructFRC9RefStruct",
		"__ct__10TObjectPtrFRC9RefStruct",
		// the public API the ROM does not call
		"__ct__10TIdleTimerFv", "Init__10TIdleTimerFUl9TimeUnitsN21", "Start__10TIdleTimerFv",
		"Start__10TIdleTimerFP6TUPort", "Stop__10TIdleTimerFv", "Reset__10TIdleTimerFv",
		"Reset__10TIdleTimerFUl9TimeUnits", "Reset__10TIdleTimerFUl9TimeUnitsP6TUPort",
		"ResetIdle__14TAEventHandlerFUl9TimeUnitsP6TUPort", "DoCommand__5TViewFP8TCommand",
		"RealDoCommand__5TViewFP8TCommand",
		"CallService__21TEndpointEventHandlerFUlP14TUAsyncMessageP7TAEventlT3T4T1Uc",
		"CallServiceBlocking__21TEndpointEventHandlerFUlP7TAEventlT2T3T1",
		"GetPrivatePortId__21TEndpointEventHandlerFv", "GetSyncPortId__21TEndpointEventHandlerFv",
		"__nw__FUiPv", "GetError__14TAppWorldStateFv", "RefToUniChar__FRC6RefVar",
		"FrameHasSlot__FRC6RefVarT1", "IsSubclass__FRC6RefVarT1", "ROMSoupBounds__FPPcT1",
		"HasDigits__FPUs", "ComputeCRC__6TCRC16FR11CBufferList", "Add__9TUCTTableFP5TTaskUl",
		"Remove__9TUCTTableFUl", "Remove__9TUCTTableFP5TTask", "HeldBy__9TUCTTableFP5TTaskUl",
	};
	TestRuntimeForms();
	TestPublicAPI();
	for (const char* n : kReached)
		if (!PackageNativeCPUAnswers(n))
		{
			failures++;
			printf("FAIL: %s is not answered\n", n);
		}
	if (failures == 0)
		printf("test_PackageNativeCPU: all passed\n");
	else
		printf("test_PackageNativeCPU: %d failures\n", failures);
	return failures != 0;
}
