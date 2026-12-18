/*
	File:		host/remarkable/Slumber.cpp

	Contains:	The tablet's own sleep (Slumber.h).
*/

#include "Newton.h"
#include "hal/host/Host.h"
#include "Slumber.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/eventfd.h>
#include <sys/timerfd.h>
#include <time.h>
#include <unistd.h>
#include <atomic>
#include <mutex>

// how long the lock is still held once the Newton is off: the lock screen's
// update on the glass, and the panel's power away (3.5 s after the last
// update, 4.1 at most: epdtest.py --bench)
static const long	kSettleMs = 5000;
// and how long it is held when a touch or the button has resumed the tablet:
// what did may have been over before the glass could tell of it
static const long	kResumedMs = 3000;

static std::mutex	gLock;				// the wake lock's state, and whether a wake is on its way
static bool			gHeld = false;
static bool			gWoken = false;
static std::atomic<bool>	gAsleep(false);
static int			gWakeFd = -1;
static int			gTimerFd = -1;
static int			gResumeFd = -1;
static char			gWakeLock[256], gWakeUnlock[256];


static bool
WriteName(const char* path)
{
	int fd = open(path, O_WRONLY | O_APPEND | O_CLOEXEC);
	if (fd < 0)
		return false;
	bool done = write(fd, "newton\n", 7) == 7;
	close(fd);
	return done;
}


// (both with gLock held)
static void
Hold(void)
{
	if (!gHeld)
		gHeld = WriteName(gWakeLock);
}


static void
Release(void)
{
	if (gHeld && WriteName(gWakeUnlock))
		gHeld = false;
}


static double
BootSeconds(void)
{
	struct timespec t;
	clock_gettime(CLOCK_BOOTTIME, &t);		// (the suspends counted)
	return (double) t.tv_sec + (double) t.tv_nsec / 1e9;
}


// a timer that is never due, but that ends its wait when the clock is set -
// and a resume sets it
static void
ArmResume(void)
{
	struct itimerspec never;
	memset(&never, 0, sizeof(never));
	struct timespec now;
	clock_gettime(CLOCK_REALTIME, &now);
	never.it_value.tv_sec = now.tv_sec + 10L * 365 * 24 * 60 * 60;
	uint64_t count;
	if (read(gResumeFd, &count, sizeof(count)) < 0)
		;									// (ECANCELED, once for each)
	timerfd_settime(gResumeFd, TFD_TIMER_ABSTIME | TFD_TIMER_CANCEL_ON_SET, &never, nullptr);
}


// whether the glass or the power button resumed the tablet, and not its
// Wi-Fi, say: the interrupt that did, by its name
static bool
ResumedByUser(void)
{
	int irq = -1;
	FILE* f = fopen("/sys/power/pm_wakeup_irq", "r");
	if (f == nullptr)
		return false;
	if (fscanf(f, "%d", &irq) != 1)
		irq = -1;
	fclose(f);
	bool user = false;
	char line[256];
	f = irq >= 0 ? fopen("/proc/interrupts", "r") : nullptr;
	while (f != nullptr && fgets(line, sizeof(line), f) != nullptr)
		if (atoi(line) == irq && strchr(line, ':') != nullptr)
			user = strstr(line, "elants") != nullptr || strstr(line, "pwrkey") != nullptr;
	if (f != nullptr)
		fclose(f);
	return user;
}


// the Newton is off: the lock let go until a wake, or until the Newton wants
// to look at its clock again
static void
SleepWait(ULong milliseconds)
{
	struct pollfd wake[3] = { { gWakeFd, POLLIN, 0 }, { gTimerFd, POLLIN, 0 }, { gResumeFd, POLLIN, 0 } };
	uint64_t count;
	gAsleep.store(true);
	long settle = milliseconds < (ULong) kSettleMs ? (long) milliseconds : kSettleMs;
	if (poll(wake, 1, (int) settle) == 0 && milliseconds > (ULong) kSettleMs)
	{
		// an alarm clock's timer: it resumes a suspended tablet
		ULong left = milliseconds - (ULong) kSettleMs;
		struct itimerspec due;
		memset(&due, 0, sizeof(due));
		due.it_value.tv_sec = (time_t) (left / 1000);
		due.it_value.tv_nsec = (long) (left % 1000) * 1000000 + 1;
		timerfd_settime(gTimerFd, 0, &due, nullptr);
		double began = BootSeconds();
		{
			std::lock_guard<std::mutex> hold(gLock);
			if (!gWoken)
				Release();
		}
		fprintf(stderr, "[host] the tablet may sleep\n");
		ArmResume();
		for (;;)
		{
			wake[0].revents = wake[1].revents = wake[2].revents = 0;
			if (poll(wake, 3, -1) < 0 && errno != EINTR)
				break;
			if (((wake[0].revents | wake[1].revents) & POLLIN) != 0)
				break;
			if (wake[2].revents == 0)
				continue;
			ArmResume();
			if (!ResumedByUser())
				continue;
			{
				std::lock_guard<std::mutex> hold(gLock);
				Hold();
			}
			fprintf(stderr, "[host] the tablet resumed by a touch or the button\n");
			poll(wake, 2, (int) kResumedMs);
			std::lock_guard<std::mutex> hold(gLock);
			if (!gWoken)
				Release();
		}
		{
			std::lock_guard<std::mutex> hold(gLock);
			Hold();
		}
		fprintf(stderr, "[host] the tablet awake after %.0f s: %s\n", BootSeconds() - began, (wake[0].revents & POLLIN) != 0 ? "woken" : "the time");
		memset(&due, 0, sizeof(due));
		timerfd_settime(gTimerFd, 0, &due, nullptr);
	}
	gAsleep.store(false);
	std::lock_guard<std::mutex> hold(gLock);
	gWoken = false;
	while (read(gWakeFd, &count, sizeof(count)) > 0)
		;
}


// something woke it (the window's thread, or any): the lock first, or the
// tablet could go back to sleep before the Newton has run
static void
SleepWake(void)
{
	std::lock_guard<std::mutex> hold(gLock);
	gWoken = true;
	Hold();
	uint64_t one = 1;
	if (write(gWakeFd, &one, sizeof(one)) < 0)
		;
}


bool
SlumberAsleep(void)
{
	return gAsleep.load();
}


bool
SlumberStart(void)
{
	const char* where = getenv("NEWTON_RM_WAKE_DIR");
	if (where == nullptr)
		where = "/sys/power";
	snprintf(gWakeLock, sizeof(gWakeLock), "%s/wake_lock", where);
	snprintf(gWakeUnlock, sizeof(gWakeUnlock), "%s/wake_unlock", where);
	gWakeFd = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
	gTimerFd = timerfd_create(CLOCK_BOOTTIME_ALARM, TFD_NONBLOCK | TFD_CLOEXEC);
	if (gTimerFd < 0)
		gTimerFd = timerfd_create(CLOCK_BOOTTIME, TFD_NONBLOCK | TFD_CLOEXEC);		// (not root: a test)
	gResumeFd = timerfd_create(CLOCK_REALTIME, TFD_NONBLOCK | TFD_CLOEXEC);		// (-1: poll passes over it)
	std::lock_guard<std::mutex> hold(gLock);
	if (gWakeFd >= 0 && gTimerFd >= 0)
		Hold();
	if (!gHeld)
	{
		fprintf(stderr, "[host] no wake lock (%s): the tablet's sleep is left alone\n", gWakeLock);
		return false;
	}
	gHostSleepWait = SleepWait;
	gHostSleepWake = SleepWake;
	gHostSleepWaitMost = 24 * 60 * 60 * 1000;		// (no need to look every minute: the timer resumes the tablet)
	return true;
}
