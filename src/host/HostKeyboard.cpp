/*
	File:		host/HostKeyboard.cpp

	Contains:	The host's keyboard tool.
*/

#include "HostKeyboard.h"
#include "Keyboard.h"
#include "Commands.h"
#include "NewtWorld.h"
#include "UserTasks.h"
#include "UserPorts.h"
#include "NameServer.h"
#include "os600/kernel/host/TaskRuntime.h"
#include "HostTablet.h"
#include "Inker.h"				// gHostLiveInkPen
#include "Draw.h"				// InkerLineSpans
#include "hal/host/HostPower.h"
#include "power/host/HostPowerSwitch.h"
#include "hal/host/Host.h"				// HostMonotonicNanoseconds
#include "HostPackages.h"
#include "HostOrientation.h"
#include "NewtonTime.h"
#include "FunctionProfiler.h"
#include "os600/user/host/HostKick.h"
#include <atomic>

// the key queue: a ring, one writer (the window), one reader (the task)
struct HostKey { long code; Boolean down; };
const long kHostKeyQueueSize = 256;
static HostKey			gHostKeys[kHostKeyQueueSize];
static std::atomic<long>	gHostKeyHead(0);		// the next to send
static std::atomic<long>	gHostKeyTail(0);		// the next to fill
static std::atomic<bool>	gHostQuit(false);
static THostKick			gHostKeyboardKick;		// the task woken: a key, a package, a turn, the quit


void
HostKeyboardKick(void)
{
	gHostKeyboardKick.Kick();
}


void
HostKeyboardWaitInit(void)
{
	gHostKeyboardKick.Init();
}


Boolean
HostKeyboardWait(ULong timeout)
{
	return gHostKeyboardKick.Wait(timeout);
}


void
HostKeyboardPush(long keyCode, Boolean down)
{
	HostNoteUserActivity();
	long tail = gHostKeyTail.load();
	long next = (tail + 1) % kHostKeyQueueSize;
	if (next == gHostKeyHead.load())
		return;
	gHostKeys[tail].code = keyCode;
	gHostKeys[tail].down = down;
	gHostKeyTail.store(next);
	HostKeyboardKick();
}


void
HostKeyboardQuit(void)
{
	gHostQuit.store(true);
	HostKeyboardKick();
}


// newton --limit: a windowed run ended after so long, as a headless one
// is (a test that drives the window)
static ULong	gHostTimeLimit = 0;
static TTime	gHostQuitAt;

void
HostKeyboardSetTimeLimit(ULong seconds)
{
	gHostTimeLimit = seconds;
}

static Boolean
HostTimeIsUp(void)
{
	if (gHostQuit.load())
		return true;
	if (gHostTimeLimit == 0)
		return false;
	TTime now = GetGlobalTime();
	if (CompCompare(&now.time, &gHostQuitAt.time) < 0)
		return false;
	gHostQuit.store(true);
	return true;
}


// The Newton's key codes (the ADB keyboard's) for the keys of a PC
// keyboard.  The two that are easy to get wrong are Z and Y: the ADB
// code 6 is Z and 16 is Y, which is a QWERTY keyboard's order; they were
// the other way round here, which is where they sit on the German
// QWERTZ one, so typing Z gave a y and Y gave a z.
//
// A key is named by its Windows virtual key code, which for the letters
// and digits is the ASCII code.
long
HostKeyCodeForVirtualKey(long vk)
{
	static const struct { long vk; long code; } kMap[] = {
		{ 'A', 0 }, { 'S', 1 }, { 'D', 2 }, { 'F', 3 }, { 'H', 4 }, { 'G', 5 }, { 'Z', 6 }, { 'X', 7 }, { 'C', 8 }, { 'V', 9 },
		{ 'B', 11 }, { 'Q', 12 }, { 'W', 13 }, { 'E', 14 }, { 'R', 15 }, { 'Y', 16 }, { 'T', 17 },
		{ '1', 18 }, { '2', 19 }, { '3', 20 }, { '4', 21 }, { '6', 22 }, { '5', 23 }, { '9', 25 }, { '7', 26 }, { '8', 28 }, { '0', 29 },
		{ 'O', 31 }, { 'U', 32 }, { 'I', 34 }, { 'P', 35 }, { 0x0d, 36 }, { 'L', 37 }, { 'J', 38 }, { 'K', 40 },
		{ 0xbc, 43 }, { 0xbf, 44 }, { 'N', 45 }, { 'M', 46 }, { 0xbe, 47 }, { 0x09, 48 }, { 0x20, 49 }, { 0x08, 51 }, { 0x1b, 53 },
		{ 0x11, 55 }, { 0x10, 56 }, { 0x14, 57 }, { 0x12, 58 },
		{ 0x25, 123 }, { 0x27, 124 }, { 0x28, 125 }, { 0x26, 126 },
		{ 0x2e, 117 }, { 0x24, 115 }, { 0x23, 119 }, { 0x21, 116 }, { 0x22, 121 },
		// the punctuation (the US layout's VK_OEM_* keys)
		{ 0xbd, 27 }, { 0xbb, 24 }, { 0xdb, 33 }, { 0xdd, 30 }, { 0xdc, 42 }, { 0xba, 41 }, { 0xde, 39 }, { 0xc0, 50 },
		// the keypad (VK_NUMPAD0..9, VK_MULTIPLY, VK_ADD, VK_SUBTRACT,
		// VK_DECIMAL, VK_DIVIDE, VK_CLEAR, VK_OEM_NEC_EQUAL): the ADB
		// keypad's codes, which the ROM's key maps give their characters
		{ 0x60, 82 }, { 0x61, 83 }, { 0x62, 84 }, { 0x63, 85 }, { 0x64, 86 },
		{ 0x65, 87 }, { 0x66, 88 }, { 0x67, 89 }, { 0x68, 91 }, { 0x69, 92 },
		{ 0x6a, 67 }, { 0x6b, 69 }, { 0x6d, 78 }, { 0x6e, 65 }, { 0x6f, 75 }, { 0x0c, 71 }, { 0x92, 81 }
	};
	for (unsigned i = 0; i < sizeof(kMap) / sizeof(kMap[0]); i++)
		if (kMap[i].vk == vk)
			return kMap[i].code;
	return -1;
}


// The keys queued so far, each sent as a 'keyb event - an RPC the world
// replies to with the repeat rates
void
HostKeyboardSendKeys(TUPort* newtPort)
{
	KeyboardEvent reply(aeKeyUp, 0);
	ULong replySize = 0;
	while (gHostKeyHead.load() != gHostKeyTail.load())
	{
		HostKey key = gHostKeys[gHostKeyHead.load()];
		gHostKeyHead.store((gHostKeyHead.load() + 1) % kHostKeyQueueSize);
		// the keyboard connected before its first key, as a Newton
		// keyboard's driver says so when it is plugged in: connecting clears
		// the hard key map (TRootView::RealDoCommand), so a Shift held as
		// the first key was forgotten and the first letter came out small
		if (!gKeyboardConnected)
		{
			KeyboardEvent connect(aeKeyboardConnected, 1);
			newtPort->SendRPC(&replySize, &connect, sizeof(connect), &reply, sizeof(reply));
		}
		KeyboardEvent event(key.down ? aeKeyDown : aeKeyUp, key.code);
		newtPort->SendRPC(&replySize, &event, sizeof(event), &reply, sizeof(reply));
	}
}


// The task: the newt world's port found by name, then the queued keys sent
// as 'keyb events (each an RPC the world replies to with the repeat rates),
// the dropped packages and the device's turning, each time something is
// queued (gHostKeyboardKick: it waits rather than looking every 10 ms, which
// woke the machine a hundred times a second - os600/user/host/HostKick.h);
// the run ended when the window says so.
void
HostKeyboardToolTask(void)
{
	if (gHostTimeLimit != 0)
		gHostQuitAt = GetGlobalTime() + TTime(gHostTimeLimit, kSeconds);	// (a TTimeout of seconds overflows past 582)
	TUNameServer nameServer;
	TObjectId portId = 0;
	ULong spec = 0;
	while (!HostTimeIsUp() && nameServer.Lookup("newt", "TUPort", &portId, &spec) != noErr)
		Sleep(20 * kMilliseconds);
	if (portId != 0)
	{
		TUPort newtPort(portId);
		while (!gNewtIsAliveAndWell && !HostTimeIsUp())
			Sleep(20 * kMilliseconds);
		// (no 'connected' event up front: the machine is a bare MessagePad
		//  until a key is pressed, and the first key connects the keyboard
		//  just before it is sent - so a fresh note has no caret waiting
		//  for typing, and writing goes where it is written)
		gHostKeyboardKick.Init();
		while (!HostTimeIsUp())
		{
			HostKeyboardSendKeys(&newtPort);
			HostSendQueuedPackages();		// (a package dropped onto the window)
			HostSendAskedOrientation();		// (the device turned: host/HostOrientation.h)
			gHostKeyboardKick.Wait(gHostTimeLimit != 0 ? 1 * kSeconds : kNoTimeout);	// (--limit: looked at once a second)
		}
	}
	NSProfilerFinish();				// (NEWTON_NS_PROFILE's report, written while a task can still read the heap)
	HostStopTasks();
}


static bool					gKeepWakingStroke = false;

void
HostKeyboardKeepWakingStroke(bool keep)
{
	gKeepWakingStroke = keep;
}


// the window's shims (host/win32/HostWindow.cpp calls these with C linkage)
extern "C" {

// (the pen is the tablet's own - the host's tablet driver samples it and
//  the calibration applies, hal/host/HostTablet.h; while the journal plays
//  the driver ignores it; while the machine sleeps a tap wakes it -
//  the host's power switch within the pen's reach, hal/host/HostPower.h -
//  and that stroke goes no further, unless the host keeps it
//  (HostKeyboardKeepWakingStroke): then it goes on from where it began, as
//  soon as the machine is awake and its tablet with it - a slide on the lock
//  screen both wakes the machine and unlocks it)
static std::atomic<bool>	gHostPenWoke(false);
static long					gWokeX8 = 0, gWokeY8 = 0;		// (the window's thread's, as is the next)
static unsigned long long	gWokeAwake = 0;					// when it was first seen awake (0: not yet)
static bool					gWokeDown = false;				// the pen-down given since

static void
PenWakes(long x8, long y8)
{
	gWokeX8 = x8;
	gWokeY8 = y8;
	gWokeAwake = 0;
	gWokeDown = false;
	gHostPenWoke.store(true);
	HostPowerWake(kHostPowerEventSwitch);
}


// a move of the stroke that woke it: whether it is still kept back
static bool
PenStillWaking(void)
{
	const unsigned long long kTabletUp = 200000000ULL;		// 0.2 s: the drivers' power on
	const unsigned long long kSampled = 50000000ULL;		// and the pen-down's place sampled before the next
	if (!gHostPenWoke.load())
		return false;
	if (!gKeepWakingStroke || HostPowerAsleep())
		return true;
	unsigned long long now = HostMonotonicNanoseconds();
	if (gWokeAwake == 0)
		gWokeAwake = now;
	if (now - gWokeAwake < kTabletUp)
		return true;
	if (!gWokeDown)
	{
		gWokeDown = true;
		HostTabletRawPenDownFine(gWokeX8, gWokeY8);
	}
	if (now - gWokeAwake < kTabletUp + kSampled)
		return true;
	gHostPenWoke.store(false);
	return false;
}

void
HostWindowPenDown(long x, long y)
{
	if (HostPowerAsleep())
	{
		PenWakes(x * 8, y * 8);
		return;
	}
	HostTabletRawPenDown(x, y);
}

void
HostWindowPenMove(long x, long y)
{
	if (PenStillWaking())
		return;
	HostTabletRawPenMove(x, y);
}

// the same in eighths of a pixel (host/remarkable/HostWindow.cpp: the panel
// is finer than the display it shows)
void
HostWindowPenDownFine(long x8, long y8)
{
	if (HostPowerAsleep())
	{
		PenWakes(x8, y8);
		return;
	}
	HostTabletRawPenDownFine(x8, y8);
}

void
HostWindowPenMoveFine(long x8, long y8)
{
	if (PenStillWaking())
		return;
	HostTabletRawPenMoveFine(x8, y8);
}

// where the Newton will put a window point, the pen calibration applied
void
HostWindowCalibrated8(long x8, long y8, long* cx8, long* cy8)
{
	HostTabletCalibrated8(x8, y8, cx8, cy8);
}

// the points of the Newton's samples, for a window drawing the pen's line
// itself (HostTabletNextSample)
void
HostWindowKeepPenSamples(void)
{
	HostTabletKeepSamples();
}

int
HostWindowNextPenSample(long* x8, long* y8, int* starts)
{
	Boolean s;
	if (!HostTabletNextSample(x8, y8, &s))
		return 0;
	*starts = s ? 1 : 0;
	return 1;
}

// the Newton's live ink, for a window drawing the pen's line as the ink
// will be: the pen's size now (0: none - no inker yet, or the stroke world
// has had the inker stop inking this stroke: InkerOff), and a segment's
// pixels on a display width x height (InkerLineSpans; damaged: left, top,
// right, bottom)
int
HostWindowInkPen(void)
{
	return gHostLiveInkPen.load();
}

int
HostWindowInkSpans(long fromH, long fromV, long toH, long toV, long pen, long width, long height,
				   long* damaged, void (*span)(long y, long a, long b, void* context), void* context)
{
	Point from, to, size;
	from.h = (short) fromH; from.v = (short) fromV;
	to.h = (short) toH; to.v = (short) toV;
	size.h = size.v = (short) pen;
	Rect bounds, drawn;
	SetRect(&bounds, 0, 0, (short) width, (short) height);
	if (!InkerLineSpans(from, to, size, &bounds, &drawn, span, context))
		return 0;
	damaged[0] = drawn.left; damaged[1] = drawn.top; damaged[2] = drawn.right; damaged[3] = drawn.bottom;
	return 1;
}

void
HostWindowPenUp(void)
{
	if (gHostPenWoke.exchange(false) && !gWokeDown)
		return;
	HostTabletRawPenUp();
}

// F12 is the power switch and F11 the backlight button (the Windows
// virtual key codes, whichever host the window is on); while the machine
// sleeps any other key wakes it too, and goes no further
void
HostWindowKey(long virtualKey, int down)
{
	const long kVirtualKeyF11 = 0x7A, kVirtualKeyF12 = 0x7B;
	if (virtualKey == kVirtualKeyF12 || virtualKey == kVirtualKeyF11)
	{
		if (down)
			HostPowerSwitchPress(virtualKey == kVirtualKeyF12 ? 'powr' : 'bklt');
		return;
	}
	if (HostPowerAsleep())
	{
		if (down)
			HostPowerWake(kHostPowerEventSwitch);
		return;
	}
	long code = HostKeyCodeForVirtualKey(virtualKey);
	if (code >= 0)
		HostKeyboardPush(code, down != 0);
}

void
HostWindowClosed(void)
{
	HostKeyboardQuit();
}

// The window's thread has started.  It is not a Newton task, so the
// system-call stubs must refuse it rather than take gCurrentTask for it
// (kernel/host/TaskRuntime.h): everything it does from here - the pen
// records, the key queue - has to be a plain memory write.
void
HostWindowThreadStarted(void)
{
	HostAlienThread();
	HostPowerWindowOpened();			// (a tap or a key can wake the machine now)
}

}
