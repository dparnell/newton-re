/*
	File:		kernel/host/TaskRuntime.cpp

	Contains:	The host task runtime: threads standing in for the ARM's saved
				register sets, a baton standing in for the processor.

	The baton: every task's thread waits on its own condition until the
	runtime marks it running; the thread giving up the processor marks the
	next one and then waits itself.  At no time do two of them run, so the
	kernel needs no more protection than on the MessagePad.

	What a switch does is what SWIBoot's exit path does after picking:
	gCurrentTask is already the pick (SWIExitSchedule); the resumed thread
	calls SwapInGlobals and loads the domain access word, then carries on
	where it stopped - inside its stub, which then reads its results from the
	saved registers - or, if it is new or the kernel changed its pc, at the
	function the pc names.
*/

#include <condition_variable>		// before the DDK headers, whose macros upset libc++
#include <map>
#include <mutex>
#include <atomic>
#include <chrono>
#include <thread>

#include "TaskRuntime.h"
#include "Boot.h"
#include "TaskSwitch.h"
#include "Scheduler.h"
#include "TimerEngine.h"
#include "KernelGlobals.h"
#include "CompMath.h"
#include "hal/Atomic.h"

#include "hal/Timer.h"
#include "hal/RealTimeClock.h"
#include "os600/kernel/RealTimeClock.h"		// (by its directory: hal has one of that name)
#include "hal/MMU.h"
#include "hal/host/Host.h"
#include "hal/host/HostInterruptSources.h"
#include "MonitorGlue.h"

#include <stdio.h>
#include <stdlib.h>
#ifdef _WIN32
// (not <windows.h>, whose Sleep and Yield are the Newton's names too)
extern "C" __declspec(dllimport) void __stdcall ExitThread(unsigned long exitCode);
#elif defined(ESP_PLATFORM)
// the ESP32-S3 host (src/host/esp32): a task's thread is a FreeRTOS task,
// made and ended by the board's side (esp32main.cpp) - FreeRTOS's headers
// and the Newton's do not mix
extern "C" {
	int		HostDeviceStartThread(void (*entry)(void*), void* arg, size_t stackBytes);
	[[noreturn]] void	HostDeviceEndThread(void);
}
#else
#include <unistd.h>
#include <sys/syscall.h>
#include <sys/mman.h>
#include <pthread.h>
#include <vector>
#endif


struct HostTaskContext
{
	Boolean				fHasThread = false;
	Boolean				fRunning = false;		// holds the baton (or has just been handed it)
	Boolean				fDead = false;			// its task was deleted: the thread ends
	std::condition_variable	fTurn;				// what the task's thread waits on for the baton
};

// Each task's thread waits for the baton on a condition of its own
// (HostTaskContext::fTurn), so that handing it over wakes the one thread
// that takes it.  (With one condition shared by all of them every handover
// woke every parked thread - some ninety in a booted newton - to look and
// sleep again, which was most of the processor time the host used while
// the Newton sat idle.)
//
// The baton, the run's own condition and the contexts with theirs are made
// once and never destroyed.  The run ends with task threads still parked on
// them (see below, and docs/host-runtime.md: "the run ends by leaving parked
// threads to the process exit"), and destroying a condition variable
// somebody is waiting on is undefined: glibc's pthread_cond_destroy waits
// for its waiters to leave, so a static one destroyed on the way out of
// main hung the process after every check had passed - which is what every
// test that boots the OS did on Linux.  Windows' own destructor happens not
// to wait, which is why it was never seen there.  (A deleted task's context
// is ended with its thread: see HostTaskDeleted.)
static std::mutex&						gBaton = *new std::mutex;
static std::condition_variable&			gBatonChanged = *new std::condition_variable;
static std::map<TTask*, HostTaskContext*>	gContexts;
static TTask*							gRunningTask = nil;		// whose thread holds the baton
static thread_local HostTaskContext*	gMyContext = nil;		// the calling task thread's own
static std::atomic<unsigned long>		gHandovers(0);			// bumped every time the baton is taken (and by HostTaskBusy)
void									(*gHostStallReportHook)(void) = nil;
static Boolean							gStopRequested = false;
Boolean									gHostTasksStopping = false;


static void Trampoline(TTask* task, HostTaskContext* ctx);

/*------------------------------------------------------------------------------
	A task's thread: made, and its stack given back when it has ended.

	On Windows a std::thread, detached, and a deleted task's thread ends with
	ExitThread, which frees its stack.  On Linux the thread is a pthread
	over a stack of our own (mmap'd, a guard page at its foot), because a
	deleted task's thread ends with the raw exit system call - its frames
	not unwound, see EndThisThread - and glibc gives a stack back only when
	its thread ends through pthread_exit: a stack of glibc's own would stay
	mapped for good, eight megabytes a task.  So the dead thread puts itself
	on the graveyard before it exits, and the next thread made (or the next
	task deleted) joins each one the kernel has finished with
	(pthread_tryjoin_np, which waits for nothing) and unmaps its stack.
	(Elsewhere - macOS - the same pthread and stack, but no raw exit: see
	EndThisThread.)
------------------------------------------------------------------------------*/

#ifdef _WIN32

static void
StartTaskThread(TTask* task, HostTaskContext* ctx)
{
	std::thread(Trampoline, task, ctx).detach();
}

static void
ReapEndedThreads(void)
{ }

#elif defined(ESP_PLATFORM)

// The ESP32-S3: a FreeRTOS task with a stack of gTaskStackSize in PSRAM, on
// the core the Newton has (the board's side keeps the stacks and gives each
// back once FreeRTOS has finished with a deleted task).  48 KB: a 32-bit
// x86 build's deepest task stack was 24 KB (tools/host/stackdepth.sh), and
// Xtensa's register windows make its frames bigger.
const size_t	kTaskStackSize = 48 * 1024;
static size_t	gTaskStackSize = kTaskStackSize;

struct TaskThread
{
	TTask*		fTask;
	HostTaskContext* fContext;
};

static void
TaskThreadEntry(void* arg)
{
	TaskThread t = *(TaskThread*) arg;
	delete (TaskThread*) arg;
	Trampoline(t.fTask, t.fContext);
}

static void
StartTaskThread(TTask* task, HostTaskContext* ctx)
{
	TaskThread* t = new TaskThread{ task, ctx };
	if (!HostDeviceStartThread(TaskThreadEntry, t, gTaskStackSize))
	{
		fprintf(stderr, "[host] a task's thread could not be made\n");
		abort();
	}
}

static void
ReapEndedThreads(void)
{ }

#else

const size_t	kTaskStackSize = 8 * 1024 * 1024;		// (Linux's default; macOS's is 512 KB)
static size_t	gTaskStackSize = kTaskStackSize;		// (HostSetTaskStackSize)

struct TaskThread
{
	pthread_t	fThread;
	void*		fStack;
	TTask*		fTask;
	HostTaskContext* fContext;
};

static std::mutex&				gGraveyardLock = *new std::mutex;
static std::vector<TaskThread>&	gGraveyard = *new std::vector<TaskThread>;	// ended, not yet joined
static thread_local TaskThread	gMyThread;		// the calling task thread's own

static void*
TaskThreadEntry(void* arg)
{
	TaskThread* t = (TaskThread*) arg;
	gMyThread = *t;
	gMyThread.fThread = pthread_self();		// (not t's: StartTaskThread)
	delete t;
	Trampoline(gMyThread.fTask, gMyThread.fContext);
	return nullptr;
}

static void
ReapEndedThreads(void)
{
#if defined(__linux__) && !defined(__ANDROID__)		// (bionic has no pthread_tryjoin_np: as on macOS, ended threads are not reaped)
	std::lock_guard<std::mutex> lock(gGraveyardLock);
	for (size_t i = 0; i < gGraveyard.size(); )
	{
		if (pthread_tryjoin_np(gGraveyard[i].fThread, nullptr) == 0)
		{
			munmap(gGraveyard[i].fStack, gTaskStackSize);
			gGraveyard[i] = gGraveyard.back();
			gGraveyard.pop_back();
		}
		else
			i++;
	}
#endif
}

static void
StartTaskThread(TTask* task, HostTaskContext* ctx)
{
	ReapEndedThreads();
	void* stack = mmap(nullptr, gTaskStackSize, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	if (stack == MAP_FAILED)
	{
		fprintf(stderr, "[host] no memory for a task's stack\n");
		abort();
	}
	mprotect(stack, (size_t) getpagesize(), PROT_NONE);		// (the guard page)
	TaskThread* t = new TaskThread{ pthread_t(), stack, task, ctx };
	pthread_attr_t attr;
	pthread_attr_init(&attr);
	pthread_attr_setstack(&attr, stack, gTaskStackSize);
	// (the new thread's id into a variable of our own, not into t: the
	// thread may run - and delete t - before pthread_create returns, and
	// macOS's stores the id after making the thread, so it wrote into a
	// freed block; the allocator caught it at the next new TaskThread, under
	// load - docs/host-macos.md; Linux never showed it.  The thread takes
	// its own id, pthread_self.)
	pthread_t thread;
	if (pthread_create(&thread, &attr, TaskThreadEntry, t) != 0)
	{
		fprintf(stderr, "[host] a task's thread could not be made\n");
		abort();
	}
	pthread_attr_destroy(&attr);
}

#endif


void
HostSetTaskStackSize(size_t bytes)
{
#if defined(ESP_PLATFORM)
	gTaskStackSize = bytes < 8 * 1024 ? 8 * 1024 : (bytes + 15) & ~(size_t) 15;
#elif !defined(_WIN32)
	// (whole pages, and room for the guard page and a frame or two)
	size_t page = (size_t) getpagesize();
	if (bytes < 4 * page)
		bytes = 4 * page;
	gTaskStackSize = (bytes + page - 1) & ~(page - 1);
#else
	(void) bytes;						// (std::thread: the system's size)
#endif
}


static HostTaskContext*
ContextFor(TTask* task)
{
	HostTaskContext*& ctx = gContexts[task];
	if (ctx == nil)
		ctx = new HostTaskContext;
	return ctx;
}


// What SWIBoot does on the way back into a task.
static void
Resume(TTask* task)
{
	SwapInGlobals(task);
	SetDomainAccessControl(DomainAccessFor(task));
}


// Ends the calling thread where it stands, its stack not unwound: it is a
// deleted task's, and what its frames would destroy on the way out (the
// RefVars, the exception handlers, whatever the task was blocked in) is the
// machine's, which another task is running meanwhile.  (Windows frees the
// thread's stack; Linux's raw exit leaves glibc the stack's address space,
// though not the thread.)
[[noreturn]] static void
EndThisThread(void)
{
#ifdef _WIN32
	ExitThread(0);
#elif defined(ESP_PLATFORM)
	HostDeviceEndThread();
#elif defined(__linux__)
	{
		// (on the graveyard first: the next thread made joins it once the
		// kernel has finished with it, and gives its stack back)
		std::lock_guard<std::mutex> lock(gGraveyardLock);
		gGraveyard.push_back(gMyThread);
	}
	for (;;)
		syscall(SYS_exit, 0);
#else
	// (macOS has no raw thread exit - SYS_exit there ends the process - so
	// the thread is left parked, its stack with it: docs/host-macos.md)
	std::mutex parked;
	std::unique_lock<std::mutex> lock(parked);
	std::condition_variable never;
	for (;;)
		never.wait(lock);
#endif
}


// Waits until `task` holds the baton (the calling thread is its thread).
// The thread's own context is the one waited on, not the map's: a task
// that deletes itself is no longer in the map by the time it gives the
// baton away (and a new task may have its address).
static void
WaitForBaton(TTask* task, std::unique_lock<std::mutex>& lock)
{
	HostTaskContext* ctx = gMyContext != nil ? gMyContext : ContextFor(task);
	ctx->fTurn.wait(lock, [&] { return ctx->fRunning || gStopRequested || ctx->fDead; });
	if (ctx->fDead && !gStopRequested)
	{
		// the task was deleted: its thread goes too, as on the MessagePad
		// its register set would simply never be loaded again
		lock.unlock();
		delete ctx;				// (nobody else waits on its condition)
		EndThisThread();
	}
	if (gStopRequested)
	{
		// the run is over; this thread has nothing more to do and is left here
		ctx->fTurn.wait(lock, [] { return false; });
	}
	gRunningTask = task;
	gHandovers.fetch_add(1);
}


// A task's thread: run whatever the saved pc names, for as long as the kernel
// keeps redirecting it.  Never inlined into the thread's entry: on the
// ESP32-S3 a catch in a FreeRTOS task's outermost function is never reached
// (the Xtensa unwinder cannot step through that frame, and the throw ends in
// std::terminate), while one a call further in is - docs/host-tdeck-pro.md.
// The calling thread named after its task, "nt-" and the kernel's four
// characters ("nt-inkr"), so that top -H, ps -T or a debugger tells the
// tasks apart (docs/host-runtime.md).  Where the host has no names for
// threads, nothing.
static void
NameTaskThread(TTask* task)
{
#if (defined(__linux__) || defined(__APPLE__)) && !defined(ESP_PLATFORM)
	char name[8] = "nt-";
	ULong code = task != nil ? task->fName : 0;
	for (long i = 0; i < 4; i++)
	{
		char c = (char) (code >> (24 - i * 8));
		name[3 + i] = (c > 32 && c < 127) ? c : '_';
	}
	name[7] = 0;
#if defined(__APPLE__)
	pthread_setname_np(name);
#else
	pthread_setname_np(pthread_self(), name);
#endif
#else
	(void) task;
#endif
}


static void __attribute__((noinline))
Trampoline(TTask* task, HostTaskContext* ctx)
{
	gMyContext = ctx;
	{
		std::unique_lock<std::mutex> lock(gBaton);
		WaitForBaton(task, lock);
	}
	NameTaskThread(task);		// (its name is set by now: the task has been made)
	Resume(task);
	for (;;)
	{
		try
		{
			// entered as on the ARM: with r0-r3 as its arguments
			typedef void (*EntryProc)(TRegister, TRegister, TRegister, TRegister);
			EntryProc entry = (EntryProc) task->fRegister[kcPC];
			TRegister* r = task->fRegister;
			entry(r[kcR0], r[kcR1], r[kcR2], r[kcR3]);
			// a task proc that returns goes to BadExit (the ROM sets lr to it
			// in TTask::Init)
			task->fRegister[kcPC] = (TRegister) BadExit;
		}
		catch (TTaskRedirect&)
		{
			// fRegister[kcPC] is the new pc; go round
		}
	}
}


// The kernel changed the task's pc while it was blocked.  A function that
// never returns (Throw longjmps to a handler on this stack, TaskKillSelf
// ends the task) is entered here, with the stack as it is - as the ARM would
// resume it; MonitorEntryGlue needs the stack empty, so for it the stub is
// unwound to the trampoline, which calls it.
static void
Redirect(TTask* self)
{
	TRegister pc = self->fRegister[kcPC];
	if (pc == (TRegister) MonitorEntryGlue)
		throw TTaskRedirect{ pc };
	typedef void (*EntryProc)(TRegister, TRegister, TRegister, TRegister);
	TRegister* r = self->fRegister;
	((EntryProc) pc)(r[kcR0], r[kcR1], r[kcR2], r[kcR3]);
	fprintf(stderr, "[host] a redirected task entry returned\n");
	abort();
}


// Hands the baton to `next` and waits until `self` has it again.
static void
SwitchTo(TTask* self, TTask* next)
{
	std::unique_lock<std::mutex> lock(gBaton);
	HostTaskContext* ctx = ContextFor(next);
	ctx->fRunning = true;
	if (!ctx->fHasThread)
	{
		ctx->fHasThread = true;
		StartTaskThread(next, ctx);
	}
	(gMyContext != nil ? gMyContext : ContextFor(self))->fRunning = false;
	ctx->fTurn.notify_one();
	WaitForBaton(self, lock);
}


static void DeliverDueInterrupts();

// The handlers run in what is IRQ mode on the MessagePad: gHostInterruptLevel
// makes IsSuperMode say so, so that a dual-mode routine a handler calls
// (GetGlobalTime, from the serial tool's receive interrupt) takes the
// supervisor path instead of making a system call on the interrupted task's
// behalf - which Enter refuses (SWI.cpp).
void
HostDeliverInterrupts()
{
	gHostInterruptLevel++;
	DeliverDueInterrupts();
	gHostInterruptLevel--;
}


static void
DeliverDueInterrupts()
{
	Int64 now;
	GetClock(&now);
	if (gHostAlarmArmed && CompCompare(&now, &gHostAlarmTime) >= 0)
	{
		gHostAlarmArmed = false;
		TimerInterruptHandler();
	}
	if (gHostRTCAlarmArmed && GetRealTimeClock() >= gHostRTCAlarmSeconds)
	{
		gHostRTCAlarmArmed = false;
		TRealTimeClock::Alarm();				// the real-time clock's alarm interrupt
	}
	if (gHostTimeSliceArmed && gHostInterruptEnabled && CompCompare(&now, &gHostTimeSliceDeadline) >= 0)
	{
		gHostTimeSliceArmed = false;
		PreEmptiveTimerInterruptHandler();
	}
	HostDeliverInterruptSources(&now);			// the host drivers' interrupts (hal/host/HostInterruptSources.h)
}


Boolean
HostSWIExit(TTask* self, TRegister marker)
{
	HostDeliverInterrupts();
	TTask* next = SWIExitSchedule();
	if (next == self)
	{
		SetDomainAccessControl(DomainAccessFor(self));
		return false;
	}
	SwitchTo(self, next);
	Resume(self);
	// (marker + 4 is not a redirection: it is the semaphore stub's "one word
	// further on" - a blocked op failed by TSemaphore's destructor - which
	// the stub reads itself)
	if (self->fRegister[kcPC] != marker && self->fRegister[kcPC] != marker + 4)
		Redirect(self);
	return true;
}


// The idle task: SleepTask's PauseSystem loop.  With nothing to wait for on
// the controllable clock the system is finished - every task is blocked with
// no timer to wake it - and the run ends.
void
HostIdleTask()
{
	TTask* self = gCurrentTask;
	// (NEWTON_TRACE_IDLE, tools/host/README.md: what the machine waits for
	// each time it waits, and how long)
	static const bool trace = getenv("NEWTON_TRACE_IDLE") != nullptr;
	for (;;)
	{
		Boolean haveDeadline = false;
		Int64 deadline = { 0, 0 };
		const char* what = "nothing";
		if (gHostAlarmArmed)
		{
			deadline = gHostAlarmTime;
			haveDeadline = true;
			what = "a timer";
		}
		if (gHostTimeSliceArmed && gHostInterruptEnabled && (!haveDeadline || CompCompare(&gHostTimeSliceDeadline, &deadline) < 0))
		{
			deadline = gHostTimeSliceDeadline;
			haveDeadline = true;
			what = "the time slice";
		}
		Int64 rtc;
		if (HostRTCAlarmDeadline(&rtc) && (!haveDeadline || CompCompare(&rtc, &deadline) < 0))
		{
			deadline = rtc;
			haveDeadline = true;
			what = "the real-time clock";
		}
		Int64 source;
		if (HostInterruptSourcesDeadline(&source) && (!haveDeadline || CompCompare(&source, &deadline) < 0))
		{
			deadline = source;
			haveDeadline = true;
			what = "a host source";
		}
		if (trace)
		{
			Int64 now;
			GetClock(&now);
			Int64 left = deadline;
			CompSub(&now, &left);
			long long ticks = haveDeadline ? (long long) (((unsigned long long) (ULong) left.hi << 32) | left.lo) : -1;
			fprintf(stderr, "[idle] kernel waits for %s in %lld us\n", what, ticks < 0 ? -1LL : ticks * 1250 / 4608);
		}
		if (haveDeadline)
			HostSleepUntil(&deadline);
		else if (!gSchedule && !gWantDeferred)
		{
			fprintf(stderr, "[host] idle with nothing to wait for: stopping\n");
			HostStopTasks();
		}
		HostSWIExit(self, self->fRegister[kcPC]);
	}
}


// ROM 0x001cc550 SleepTask__Fv
// The idle loop: on the MessagePad `for (;;) PauseSystem();`, waking for each
// interrupt; here the boot thread hands over to the runtime, whose idle task
// body does the waiting.  Returns when the run ends (the ROM's never does).
void
SleepTask()
{
	HostRunTasks(gIdleTask);
}


static void
ResetEndsTheRun()
{
	HostStopTasks();
}


void
HostRunTasks(TTask* idle)
{
	gStopRequested = false;
	gHostTasksStopping = false;
	gHostResetHook = ResetEndsTheRun;
	gTaskDeletedHook = HostTaskDeleted;
	gCurrentTask = idle;
	idle->fRegister[kcPC] = (TRegister) HostIdleTask;
	std::unique_lock<std::mutex> lock(gBaton);
	HostTaskContext* ctx = ContextFor(idle);
	ctx->fRunning = true;
	ctx->fHasThread = true;
	StartTaskThread(idle, ctx);
	gBatonChanged.wait(lock, [] { return gStopRequested; });
}


void
HostStopTasks()
{
	std::unique_lock<std::mutex> lock(gBaton);
	gStopRequested = true;
	gHostTasksStopping = true;
	gBatonChanged.notify_all();
	for (std::map<TTask*, HostTaskContext*>::iterator i = gContexts.begin(); i != gContexts.end(); ++i)
		i->second->fTurn.notify_all();
	// this thread is a task's: it parks here for good
	gBatonChanged.wait(lock, [] { return false; });
}


// A task is being deleted (gTaskDeletedHook, from ~TTask).  Its thread, if
// any, is parked in WaitForBaton (or, a task deleting itself, will be once
// it has handed the baton on) and never runs the task again: it is woken to
// end itself, and its context goes with it.  The task is forgotten at once -
// a new TTask at the same address must get a context (and thread) of its
// own.  (Parked for good, as they once were, the threads of the tasks a
// session makes and deletes - the forks, the card server's helpers - grew
// by one or two a minute in a soak: tools/host/soak.py.)
// The point a loop that never enters the kernel offers it to preempt
// the task at (see TaskRuntime.h).  What the ROM's view tracking does
// is the case that needs it: a NewtonScript loop reads the stroke over
// and over without ever waiting, and on the MessagePad the inker task
// still gets the processor and finishes the stroke, so the loop ends.
// Here nothing would, and the machine would spin for good.
//
// Nothing happens unless an interrupt is actually due, and never inside
// an atomic section - SWIExitSchedule would refuse to switch there
// anyway - so a run on the controllable clock stays as deterministic as
// it was.
// The four characters of a task's name, as the kernel keeps it.
static void
TaskName(TTask* task, char* out)
{
	ULong name = task != nil ? task->fName : 0;
	for (long i = 0; i < 4; i++)
	{
		char c = (char) (name >> (24 - i * 8));
		out[i] = (c >= 32 && c < 127) ? c : '?';
	}
	out[4] = 0;
}


// What every task was doing when the machine stopped.
static void
ReportTheStall(long seconds)
{
	char name[8];
	fprintf(stderr, "[host] the machine has not run a task for %ld seconds:\n", seconds);
	TaskName(gCurrentTask, name);
	fprintf(stderr, "[host]   the kernel's current task is %s (%p)\n",
			gCurrentTask != nil ? name : "none", (void*) gCurrentTask);
	TaskName(gRunningTask, name);
	fprintf(stderr, "[host]   the baton was last taken by %s (%p)\n",
			gRunningTask != nil ? name : "none", (void*) gRunningTask);
	int atomic = 0, fiq = 0;
	HostAtomicNesting(&atomic, &fiq);
	fprintf(stderr, "[host]   atomic sections: %d, FIQ atomic: %d%s\n", atomic, fiq,
			atomic + fiq > 0 ? "  <- the scheduler may not switch here" : "");
	fprintf(stderr, "[host]   alarm %s, time slice %s, interrupts %s, deferred %s, schedule %s\n",
			gHostAlarmArmed ? "armed" : "off",
			gHostTimeSliceArmed ? "armed" : "off",
			gHostInterruptEnabled ? "on" : "off",
			gWantDeferred ? "wanted" : "none",
			gSchedule ? "wanted" : "none");
	for (std::map<TTask*, HostTaskContext*>::iterator i = gContexts.begin(); i != gContexts.end(); ++i)
	{
		TaskName(i->first, name);
		fprintf(stderr, "[host]   task %s (%p) state %#lx priority %lu%s\n",
				name, (void*) i->first, (unsigned long) i->first->fState,
				(unsigned long) i->first->fPriority,
				i->second->fRunning ? "  <- holds the baton" : "");
	}
	if (gHostStallReportHook != nil)
		gHostStallReportHook();
	fflush(stderr);
}


void
HostTaskBusy()
{
	gHandovers.fetch_add(1);
}


static void
WatchdogMain(long seconds)
{
#if defined(__linux__) && !defined(ESP_PLATFORM)
	pthread_setname_np(pthread_self(), "nt-watchdog");
#elif defined(__APPLE__)
	pthread_setname_np("nt-watchdog");
#endif
	unsigned long was = gHandovers.load();
	long quiet = 0;
	Boolean told = false;
	while (!gStopRequested)
	{
		std::this_thread::sleep_for(std::chrono::seconds(1));
		unsigned long now = gHandovers.load();
		if (now != was)
		{
			was = now;
			quiet = 0;
			told = false;
			continue;
		}
		if (++quiet >= seconds && !told)
		{
			told = true;
			ReportTheStall(quiet);
		}
	}
}


void
HostWatchdogStart(long seconds)
{
	if (seconds <= 0)
		return;
	std::thread watchdog(WatchdogMain, seconds);
	watchdog.detach();
}


void
HostPreemptionPoint()
{
	TTask* self = gCurrentTask;
	if (self == nil || gHostTasksStopping || HostIsAlienThread() || InAtomicSection())
		return;
	HostSWIExit(self, self->fRegister[kcPC]);
}


// The threads that are none of the machine's (see TaskRuntime.h).
static thread_local Boolean	gAlienThread = false;

void
HostAlienThread()
{
	gAlienThread = true;
}


Boolean
HostIsAlienThread()
{
	return gAlienThread;
}


void
HostTaskDeleted(TTask* task)
{
	std::unique_lock<std::mutex> lock(gBaton);
	std::map<TTask*, HostTaskContext*>::iterator i = gContexts.find(task);
	if (i == gContexts.end())
		return;
	HostTaskContext* ctx = i->second;
	gContexts.erase(i);
	if (!ctx->fHasThread)
		delete ctx;
	else
	{
		ctx->fDead = true;
		ctx->fTurn.notify_one();
	}
}
