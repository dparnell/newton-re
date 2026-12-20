/*
	File:		host/HostPenRecord.cpp

	Contains:	A session of writing kept in files (HostPenRecord.h).
				Host code (no ROM counterpart).
*/

#include <mutex>				// before anything else: a C header first upsets libc++'s locale support
#include <atomic>
#include <chrono>
#include <string>
#include "HostPenRecord.h"
#include "HostPasswordForm.h"
#include <stdio.h>
#include <time.h>

static std::mutex			gLock;
static std::atomic<bool>	gOn(false);			// (looked at without the lock: nothing is done while it is off)
static std::string			gDirectory;
static FILE*				gPen = nullptr;
static FILE*				gWords = nullptr;
static long					gWidth = 0, gHeight = 0;	// the display gPen is for
static bool					gDown = false;		// a stroke whose down is in the file


static double
Now(void)
{
	return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}


// a sample's time: its own, or now
static double
When(const HostPenSample* sample)
{
	return sample != nullptr && sample->ms >= 0 ? sample->ms : Now();
}

// a line: the time, what, where and - when known - pressure, tilt and orientation
static void
Write(const HostPenSample* sample, int what, long x8, long y8)
{
	if (sample != nullptr && sample->pressure >= 0)
		fprintf(gPen, "%.0f %d %.3f %.3f %.4f %.3f %.3f\n", When(sample), what, x8 / 8.0, y8 / 8.0,
				sample->pressure, sample->tilt, sample->orientation);
	else
		fprintf(gPen, "%.0f %d %.3f %.3f\n", When(sample), what, x8 / 8.0, y8 / 8.0);
}

// a new file, never one that is there: two in the same second are numbered
static FILE*
OpenNew(const char* kind, const std::string& ending)
{
	char stamp[32];
	time_t now = time(nullptr);
	strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", localtime(&now));
	for (int n = 1; n < 100; n++)
	{
		std::string path = gDirectory + "/" + kind + "-" + stamp + (n > 1 ? "." + std::to_string(n) : "") + ending + ".log";
		if (FILE* there = fopen(path.c_str(), "r"))
		{
			fclose(there);
			continue;
		}
		return fopen(path.c_str(), "w");
	}
	return nullptr;
}


static void
Close(FILE** file)
{
	if (*file != nullptr)
		fclose(*file);
	*file = nullptr;
}


// the pen file for a display of this size: a new one when the size changes
static void
PenFileFor(long width, long height)
{
	if (gPen == nullptr || width != gWidth || height != gHeight)
	{
		Close(&gPen);
		gPen = OpenNew("pen", "-" + std::to_string(width) + "x" + std::to_string(height));
		gWidth = width;
		gHeight = height;
	}
}

void
HostPenRecordDirectory(const char* path)
{
	std::lock_guard<std::mutex> hold(gLock);
	gDirectory = path != nullptr ? path : "";
}


void
HostPenRecordSwitch(bool on)
{
	std::lock_guard<std::mutex> hold(gLock);
	if (on == gOn.load())
		return;
	gDown = false;
	if (!on)
	{
		gOn.store(false);
		Close(&gPen);
		Close(&gWords);
		return;
	}
	if (gDirectory.empty())
		return;
	gWords = OpenNew("words", "");
	if (gWords != nullptr)				// (a directory that cannot be written: nothing is recorded)
		gOn.store(true);
}


bool
HostPenRecording(void)
{
	return gOn.load();
}


void
HostPenRecordDown(long x8, long y8, long width, long height, const HostPenSample* sample)
{
	if (!gOn.load())
		return;
	std::lock_guard<std::mutex> hold(gLock);
	if (!gOn.load())
		return;
	gDown = false;
	if (HostPasswordFormOpen())			// (the whole stroke left out: gDown)
		return;
	PenFileFor(width, height);
	gDown = gPen != nullptr;
	if (gDown)
		Write(sample, 0, x8, y8);
}


void
HostPenRecordMove(long x8, long y8, const HostPenSample* sample)
{
	if (!gOn.load())
		return;
	std::lock_guard<std::mutex> hold(gLock);
	if (gDown)							// (switched on in mid-stroke: from the next one)
		Write(sample, 1, x8, y8);
}


// a pen near the glass, not touching it
void
HostPenRecordHover(long x8, long y8, long width, long height, const HostPenSample* sample)
{
	if (!gOn.load())
		return;
	std::lock_guard<std::mutex> hold(gLock);
	if (!gOn.load() || gDown || HostPasswordFormOpen())	// (a hover reported in mid-stroke: not one)
		return;
	PenFileFor(width, height);
	if (gPen != nullptr)
		Write(sample, 3, x8, y8);
}


void
HostPenRecordUp(const HostPenSample* sample)
{
	if (!gOn.load())
		return;
	std::lock_guard<std::mutex> hold(gLock);
	if (!gDown)
		return;
	gDown = false;
	// (where it was lifted is the last point's; replaying looks at neither)
	fprintf(gPen, "%.0f 2 0 0\n", When(sample));
	fflush(gPen);						// (a tablet's application can end without notice)
}


void
HostPenRecordLine(const char* line)
{
	if (!gOn.load())
		return;
	std::lock_guard<std::mutex> hold(gLock);
	if (gWords == nullptr)
		return;
	fprintf(gWords, "%s\n", line);
	fflush(gWords);
}
