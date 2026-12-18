/*
	File:		host/remarkable/EpaperPanel.cpp

	Contains:	The Paper Pro Move's panel driven by newton itself, with
				xochitl and AppLoad not running (docs/host-remarkable.md,
				"The panel without AppLoad"): the vendor's own screen library,
				libqsgepaper.so, loaded when newton starts with
				NEWTON_RM_PANEL_DRIVER=epaper and used through its C++ names,
				with no Qt headers.

				What it gives over qtfb is a waveform for each update: the
				ink goes out in the pen's and everything else in the quality
				one, side by side, where AppLoad sets one waveform on its
				whole window and sleeps a second after each change.

				The library wants a QCoreApplication on the thread that uses
				it, so everything here is called on the window's thread.  It
				holds the picture in a QImage inside the EPFramebuffer (at
				0x98 or 0xb8: the one of 32 bits a pixel); the offsets are
				system 3.29.1's, so they are checked - images of the panel's
				size or the panel is refused.  (tools/remarkable/epdtest.c is
				the trial this came of; tools/remarkable/epaperstub.c stands
				in for the library on another host.)

				There is no AppLoad to hand on the fingers and the power
				button either: the touch device and the button are read here.
				The power button is the Newton's own switch, and held it
				leaves newton, as AppLoad's drag down from the top does.
*/

#include "Panel.h"
#include "Folio.h"
#include "PalmGuard.h"
#include "Slumber.h"

#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>
#include <linux/input.h>

#define nil 0

static long long
NowMs(void)
{
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (long long) now.tv_sec * 1000 + now.tv_nsec / 1000000;
}


// how long ago the kernel stamped an input event (its wall clock)
static long long
EventAge(const struct input_event& e)
{
	struct timespec now;
	clock_gettime(CLOCK_REALTIME, &now);
	return ((long long) now.tv_sec - (long long) e.time.tv_sec) * 1000 + (now.tv_nsec / 1000 - (long long) e.time.tv_usec) / 1000;
}


// the library's, by the names the linker knows them by (QRect is four ints,
// its right and bottom inclusive, passed in two registers)
struct EpaperRect { int x1, y1, x2, y2; };
enum { kEpaperPen = 0, kEpaperMono = 1, kEpaperAnimation = 2, kEpaperUI = 3, kEpaperContent = 4 };	// EPScreenMode
enum { kEpaperComplete = 1 };							// EPFramebuffer::UpdateFlag: a full refresh, with its flash
enum { kQImageRGB32 = 4, kQImageARGB32 = 5, kQImageARGB32Premultiplied = 6 };

struct EpaperLibrary
{
	void		(*fApplication)(void* self, int* argc, char** argv, int flags);
	void		(*fProcessEvents)(int flags);
	const unsigned char* (*fConstBits)(const void* image);
	long		(*fBytesPerLine)(const void* image);
	int			(*fFormat)(const void* image);
	int			(*fWidth)(const void* image);
	int			(*fHeight)(const void* image);
	void*		(*fInstance)(void);
	void		(*fSwap)(void* self, EpaperRect rect, int mode, int flags);
	void		(*fShutdown)(void* self);

	bool		Load(void);
};


bool
EpaperLibrary::Load(void)
{
	// NEWTON_EPAPER_LIBRARY: one library with all of the names (the stand-in)
	const char* other = getenv("NEWTON_EPAPER_LIBRARY");
	void* core = dlopen(other != nil ? other : "libQt6Core.so.6", RTLD_NOW | RTLD_GLOBAL);
	void* gui = core == nil || other != nil ? core : dlopen("libQt6Gui.so.6", RTLD_NOW | RTLD_GLOBAL);
	void* epd = gui == nil || other != nil ? gui : dlopen("/usr/lib/plugins/scenegraph/libqsgepaper.so", RTLD_NOW | RTLD_GLOBAL);
	if (epd == nil)
	{
		fprintf(stderr, "[host] epaper: %s\n", dlerror());
		return false;
	}
	struct { void* library; const char* name; void** into; } names[] = {
		{ core, "_ZN16QCoreApplicationC1ERiPPci", (void**) &fApplication },
		{ core, "_ZN16QCoreApplication13processEventsE6QFlagsIN10QEventLoop17ProcessEventsFlagEE", (void**) &fProcessEvents },
		{ gui, "_ZNK6QImage9constBitsEv", (void**) &fConstBits },
		{ gui, "_ZNK6QImage12bytesPerLineEv", (void**) &fBytesPerLine },
		{ gui, "_ZNK6QImage6formatEv", (void**) &fFormat },
		{ gui, "_ZNK6QImage5widthEv", (void**) &fWidth },
		{ gui, "_ZNK6QImage6heightEv", (void**) &fHeight },
		{ epd, "_ZN13EPFramebuffer8instanceEv", (void**) &fInstance },
		{ epd, "_ZN13EPFramebuffer11swapBuffersE5QRect12EPScreenMode6QFlagsINS_10UpdateFlagEE", (void**) &fSwap },
		{ epd, "_ZN19EPFramebufferSwtcon8shutdownEv", (void**) &fShutdown },
	};
	for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++)
	{
		*names[i].into = dlsym(names[i].library, names[i].name);
		if (*names[i].into == nil)
		{
			fprintf(stderr, "[host] epaper: the library has no %s\n", names[i].name);
			return false;
		}
	}
	return true;
}


class EpaperPanel : public RemarkablePanel
{
public:
						EpaperPanel();
	virtual				~EpaperPanel() { Close(); }
	virtual const char*	Name(void) { return "epaper"; }
	virtual bool		NativeSize(long* width, long* height);
	virtual bool		Open(long width, long height);
	virtual void		Close(void);
	virtual void		Finish(void);
	virtual uint16_t*	Pixels(void) { return fPixels + fTop * fPanelWidth + fLeft; }
	virtual long		RowWords(void) { return fPanelWidth; }
	virtual void		Origin(long* left, long* top) { *left = fLeft; *top = fTop; }
	virtual void		Update(long left, long top, long right, long bottom, RemarkableRefresh how);
	virtual bool		Poll(RemarkableEvent* event, long timeoutMs);
	virtual void		SetWakeFd(int fd) { fWakeFd = fd; }
	virtual bool		EachUpdatesWaveform(void) { return true; }
	virtual const char*	TouchRefused(long holdoffMs);
	virtual long		TouchContacts(void) { return fTouchFd >= 0 ? fGuard.Contacts() : -1; }

private:
	enum { kSlots = PalmGuard::kSlots, kQueued = 64 };
	struct Contact { long x, y; int id; bool on, was, moved; };

	void				OpenDevices(void);
	bool				ReadPen(RemarkableEvent* event);
	void				ReadTouch(void);
	RemarkableEvent::Kind	ReadPower(void);
	void				Queue(RemarkableEvent::Kind kind, const Contact& contact);
	bool				Queued(RemarkableEvent* event);

	EpaperLibrary		fLibrary;
	void*				fFramebuffer;
	unsigned char*		fGlass;					// the library's picture, 32 bits a pixel
	long				fGlassRow;				// bytes
	uint16_t*			fPixels;				// the window's, the whole panel
	long				fWidth, fHeight, fPanelWidth, fPanelHeight, fLeft, fTop;
	int					fWakeFd;
	long long			fLastUpdate;
	bool				fFinished;
	const bool			fTrace = getenv("NEWTON_RM_TRACE") != nil;

	int					fPenFd, fTouchFd, fPowerFd;
	int					fKeepFd;				// an epoll of the three, which keeps the tablet from suspending over an event
	long long			fPowerDownAt;			// 0: the power button is not held
	long				fPenMaxX, fPenMaxY, fPenX, fPenY;
	bool				fPenTouch, fPenWasDown, fPenMoved, fPenInRange, fRubberInRange;
	long				fTouchMaxX, fTouchMaxY;
	int					fSlot;
	Contact				fContacts[kSlots];
	PalmGuard			fGuard;
	RemarkableEvent		fQueue[kQueued];
	int					fQueueHead, fQueueCount;
	RemarkableFolio		fFolio;
};


EpaperPanel::EpaperPanel()
	:	fFramebuffer(nil), fGlass(nil), fGlassRow(0), fPixels(nil), fWidth(0), fHeight(0), fPanelWidth(0), fPanelHeight(0),
		fLeft(0), fTop(0), fWakeFd(-1), fLastUpdate(0), fFinished(false), fPenFd(-1), fTouchFd(-1), fPowerFd(-1), fKeepFd(-1), fPowerDownAt(0),
		fPenMaxX(1), fPenMaxY(1), fPenX(0), fPenY(0), fPenTouch(false), fPenWasDown(false), fPenMoved(false),
		fPenInRange(false), fRubberInRange(false), fTouchMaxX(1), fTouchMaxY(1), fSlot(0), fQueueHead(0), fQueueCount(0)
{
	memset(&fLibrary, 0, sizeof(fLibrary));
	memset(fContacts, 0, sizeof(fContacts));
}


bool
EpaperPanel::NativeSize(long* width, long* height)
{
	RemarkablePanelSize(width, height);
	fPanelWidth = *width;
	fPanelHeight = *height;
	return true;
}


bool
EpaperPanel::Open(long width, long height)
{
	if (width > fPanelWidth || height > fPanelHeight || !fLibrary.Load())
		return false;
	// (neither is ever destroyed: the library's own threads use them until
	// the process is gone)
	static int argc = 1;
	static char name[] = "newton";
	static char* argv[] = { name, nil };
	static long long application[32];		// (a QCoreApplication is two pointers)
	fLibrary.fApplication(application, &argc, argv, 0x60a00);
	fFramebuffer = fLibrary.fInstance();
	if (fFramebuffer == nil)
	{
		fprintf(stderr, "[host] epaper: no framebuffer (is xochitl still running?)\n");
		return false;
	}
	static const int kImages[] = { 0x98, 0xb8 };
	for (int i = 0; i < 2 && fGlass == nil; i++)
	{
		const void* image = (char*) fFramebuffer + kImages[i];
		int format = fLibrary.fFormat(image);
		// (a row of the library's is a multiple of 8 pixels: the Move's are
		// 960, the glass 954)
		long w = fLibrary.fWidth(image), h = fLibrary.fHeight(image);
		if ((format == kQImageRGB32 || format == kQImageARGB32 || format == kQImageARGB32Premultiplied)
		 && w >= fPanelWidth && w < fPanelWidth + 16 && h == fPanelHeight)
		{
			fGlass = (unsigned char*) fLibrary.fConstBits(image);
			fGlassRow = fLibrary.fBytesPerLine(image);
		}
	}
	if (fGlass == nil)
	{
		fprintf(stderr, "[host] epaper: the library's picture is not the panel's %ld x %ld: another version of it?\n", fPanelWidth, fPanelHeight);
		return false;
	}
	fWidth = width;
	fHeight = height;
	fLeft = (fPanelWidth - width) / 2;
	fTop = (fPanelHeight - height) / 2;
	fPixels = (uint16_t*) malloc((size_t) (fPanelWidth * fPanelHeight) * sizeof(uint16_t));
	if (fPixels == nil)
		return false;
	memset(fPixels, 0xff, (size_t) (fPanelWidth * fPanelHeight) * sizeof(uint16_t));	// white round the image
	fprintf(stderr, "[host] epaper: the panel %ld x %ld, the library's rows %ld bytes\n", fPanelWidth, fPanelHeight, fGlassRow);
	OpenDevices();
	return true;
}


// the window's thread is done: the updates under way let finish and the
// panel's power put away, on the thread that used the library
void
EpaperPanel::Finish(void)
{
	if (fFramebuffer == nil || fFinished)
		return;
	fFinished = true;
	fLibrary.fProcessEvents(0);
	fLibrary.fShutdown(fFramebuffer);
}


void
EpaperPanel::Close(void)
{
	int* fds[] = { &fPenFd, &fTouchFd, &fPowerFd, &fKeepFd };
	for (int i = 0; i < 4; i++)
		if (*fds[i] >= 0)
		{
			close(*fds[i]);
			*fds[i] = -1;
		}
	free(fPixels);
	fPixels = nil;
}


void
EpaperPanel::Update(long left, long top, long right, long bottom, RemarkableRefresh how)
{
	bool whole = left <= 0 && top <= 0 && right >= fWidth && bottom >= fHeight;
	left += fLeft;
	right += fLeft;
	top += fTop;
	bottom += fTop;
	if (whole)
	{
		left = top = 0;						// (the white round it as well)
		right = fPanelWidth;
		bottom = fPanelHeight;
	}
	if (left < 0) left = 0;
	if (top < 0) top = 0;
	if (right > fPanelWidth) right = fPanelWidth;
	if (bottom > fPanelHeight) bottom = fPanelHeight;
	if (left >= right || top >= bottom || fFinished)
		return;
	for (long y = top; y < bottom; y++)
	{
		const uint16_t* from = fPixels + y * fPanelWidth;
		uint32_t* to = (uint32_t*) (fGlass + y * fGlassRow);
		for (long x = left; x < right; x++)
		{
			uint32_t p = from[x], r = p >> 11, g = (p >> 5) & 63, b = p & 31;
			to[x] = 0xff000000u | (r << 3 | r >> 2) << 16 | (g << 2 | g >> 4) << 8 | (b << 3 | b >> 2);
		}
	}
	EpaperRect rect = { (int) left, (int) top, (int) right - 1, (int) bottom - 1 };
	// (the owner's eyes, 2026-12-17: the pen's waveform the best ink, the
	// quality one for the rest as quick as the UI one and a little cleaner,
	// no ghosts left of either)
	long long began = NowMs();
	fLibrary.fSwap(fFramebuffer, rect, how == kRefreshInk ? kEpaperPen : how == kRefreshGray ? kEpaperAnimation : kEpaperContent, how == kRefreshContent ? kEpaperComplete : 0);
	fLastUpdate = NowMs();
	if (fTrace && fLastUpdate - began > 200)
		fprintf(stderr, "[rm] the library held an update for %lld ms\n", fLastUpdate - began);
}


/*------------------------------------------------------------------------------
	The devices: the Marker, the glass and the power button, by what each
	can do.  Their axes run the panel's way on the Move (the Marker 6760 x
	11960, the glass 1248 x 2208).
------------------------------------------------------------------------------*/

void
EpaperPanel::OpenDevices(void)
{
	const size_t bits = 8 * sizeof(long);
	for (int i = 0; i < 16; i++)
	{
		char path[32], name[128] = "";
		snprintf(path, sizeof(path), "/dev/input/event%d", i);
		int fd = open(path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
		if (fd < 0)
			continue;
		unsigned long keys[KEY_MAX / (8 * sizeof(long)) + 1];
		memset(keys, 0, sizeof(keys));
		ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(keys)), keys);
		ioctl(fd, EVIOCGNAME(sizeof(name)), name);
		auto has = [&](int key) { return ((keys[key / bits] >> (key % bits)) & 1) != 0; };
		struct input_absinfo x, y;
		const char* what = nil;
		if (fPenFd < 0 && has(BTN_TOOL_PEN) && ioctl(fd, EVIOCGABS(ABS_X), &x) == 0 && ioctl(fd, EVIOCGABS(ABS_Y), &y) == 0
		 && x.maximum > 0 && y.maximum > 0)
		{
			fPenFd = fd;
			fPenMaxX = x.maximum;
			fPenMaxY = y.maximum;
			what = "the Marker";
		}
		else if (fTouchFd < 0 && !has(BTN_TOOL_PEN) && ioctl(fd, EVIOCGABS(ABS_MT_POSITION_X), &x) == 0
			  && ioctl(fd, EVIOCGABS(ABS_MT_POSITION_Y), &y) == 0 && x.maximum > 0 && y.maximum > 0)
		{
			fTouchFd = fd;
			fTouchMaxX = x.maximum;
			fTouchMaxY = y.maximum;
			what = "the glass";
		}
		else if (fPowerFd < 0 && has(KEY_POWER) && !has(KEY_Q))
		{
			fPowerFd = fd;
			what = "the power button";
		}
		if (what == nil)
			close(fd);
		else
			fprintf(stderr, "[host] epaper: %s from %s '%s'\n", what, path, name);
	}
	// EPOLLWAKEUP: from an event's coming until the next look at this epoll
	// (Poll) the tablet is not to suspend, whoever holds a wake lock - an
	// event resumes it, and it would be gone again before newton had seen why
	fKeepFd = epoll_create1(EPOLL_CLOEXEC);
	const int kept[] = { fPenFd, fTouchFd, fPowerFd };
	for (int i = 0; i < 3 && fKeepFd >= 0; i++)
		if (kept[i] >= 0)
		{
			struct epoll_event each;
			memset(&each, 0, sizeof(each));
			each.events = EPOLLIN | EPOLLWAKEUP;
			each.data.fd = kept[i];
			epoll_ctl(fKeepFd, EPOLL_CTL_ADD, kept[i], &each);
		}
	const char* major = getenv("NEWTON_RM_PALM_MAJOR");
	if (major != nil && atol(major) > 0)
		fGuard.fPalmMajor = atol(major);
}


bool
EpaperPanel::ReadPen(RemarkableEvent* event)
{
	struct input_event e;
	while (fPenFd >= 0 && read(fPenFd, &e, sizeof(e)) == (ssize_t) sizeof(e))
	{
		if (e.type == EV_ABS && e.code == ABS_X)
			{ fPenX = e.value; fPenMoved = true; }
		else if (e.type == EV_ABS && e.code == ABS_Y)
			{ fPenY = e.value; fPenMoved = true; }
		else if (e.type == EV_KEY && e.code == BTN_TOUCH)
			fPenTouch = e.value != 0;
		else if (e.type == EV_KEY && (e.code == BTN_TOOL_PEN || e.code == BTN_TOOL_RUBBER))
		{
			(e.code == BTN_TOOL_PEN ? fPenInRange : fRubberInRange) = e.value != 0;
			fGuard.MarkerRange(fPenInRange || fRubberInRange, NowMs());
		}
		else if (e.type == EV_SYN && e.code == SYN_REPORT)
		{
			bool was = fPenWasDown, moved = fPenMoved;
			fPenWasDown = fPenTouch;
			fPenMoved = false;
			if (!fPenTouch && !was)
				continue;							// hovering
			if (fPenTouch && was && !moved)
				continue;
			if (!was && fTrace && EventAge(e) > 100)
				fprintf(stderr, "[rm] the Marker down, the event %lld ms old\n", EventAge(e));
			event->kind = !was ? RemarkableEvent::kPenDown : fPenTouch ? RemarkableEvent::kPenMove : RemarkableEvent::kPenUp;
			event->x = (fPenX * (fPanelWidth - 1) + fPenMaxX / 2) / fPenMaxX;
			event->y = (fPenY * (fPanelHeight - 1) + fPenMaxY / 2) / fPenMaxY;
			return true;
		}
	}
	return false;
}


void
EpaperPanel::Queue(RemarkableEvent::Kind kind, const Contact& contact)
{
	if (fQueueCount == kQueued)
	{
		if (kind == RemarkableEvent::kTouchMove)
			return;									// (a press or a release is never lost for a move)
		fQueueHead = (fQueueHead + 1) % kQueued;
		fQueueCount--;
	}
	RemarkableEvent& event = fQueue[(fQueueHead + fQueueCount++) % kQueued];
	event.kind = kind;
	event.x = (contact.x * (fPanelWidth - 1) + fTouchMaxX / 2) / fTouchMaxX;
	event.y = (contact.y * (fPanelHeight - 1) + fTouchMaxY / 2) / fTouchMaxY;
	event.key = -1;
	event.id = contact.id;
}


bool
EpaperPanel::Queued(RemarkableEvent* event)
{
	if (fQueueCount == 0)
		return false;
	*event = fQueue[fQueueHead];
	fQueueHead = (fQueueHead + 1) % kQueued;
	fQueueCount--;
	return true;
}


// the glass's contacts (multitouch protocol B: a slot, then what is new of
// it), each frame's presses, moves and releases queued at its SYN_REPORT
void
EpaperPanel::ReadTouch(void)
{
	struct input_event e;
	while (fTouchFd >= 0 && fQueueCount < kQueued - kSlots && read(fTouchFd, &e, sizeof(e)) == (ssize_t) sizeof(e))
	{
		Contact* contact = fSlot >= 0 ? &fContacts[fSlot] : nil;
		if (e.type == EV_SYN && e.code == SYN_DROPPED)
		{
			// events were lost: every finger let go, and looked at afresh
			for (int i = 0; i < kSlots; i++)
			{
				if (fContacts[i].was)
					Queue(RemarkableEvent::kTouchUp, fContacts[i]);
				fContacts[i].on = fContacts[i].was = false;
			}
			PalmGuard fresh;
			fresh.fPalmMajor = fGuard.fPalmMajor;
			fresh.fMarkerNear = fGuard.fMarkerNear;
			fresh.fMarkerLeftAt = fGuard.fMarkerLeftAt;
			fGuard = fresh;
		}
		else if (e.type == EV_SYN && e.code == SYN_REPORT)
		{
			for (int i = 0; i < kSlots; i++)
			{
				Contact& each = fContacts[i];
				if (each.on && !each.was && fTrace)
					fprintf(stderr, "[rm] a finger down at %ld,%ld, the event %lld ms old\n", each.x, each.y, EventAge(e));
				if (each.on != each.was)
					Queue(each.on ? RemarkableEvent::kTouchDown : RemarkableEvent::kTouchUp, each);
				else if (each.on && each.moved)
					Queue(RemarkableEvent::kTouchMove, each);
				each.was = each.on;
				each.moved = false;
			}
		}
		else if (e.type != EV_ABS)
			continue;
		else if (e.code == ABS_MT_SLOT)
		{
			fSlot = e.value >= 0 && e.value < kSlots ? e.value : -1;
			fGuard.Slot(e.value);
		}
		else if (e.code == ABS_MT_TRACKING_ID)
		{
			fGuard.TrackingId(e.value, NowMs());
			if (contact != nil)
			{
				contact->on = e.value >= 0;
				if (contact->on)
					contact->id = e.value;
			}
		}
		else if (e.code == ABS_MT_TOUCH_MAJOR)
			fGuard.Major(e.value);
		else if (e.code == ABS_MT_TOOL_TYPE)
			fGuard.ToolType(e.value);
		else if (contact != nil && e.code == ABS_MT_POSITION_X)
			{ contact->x = e.value; contact->moved = true; }
		else if (contact != nil && e.code == ABS_MT_POSITION_Y)
			{ contact->y = e.value; contact->moved = true; }
	}
}


const char*
EpaperPanel::TouchRefused(long holdoffMs)
{
	fGuard.fHoldoffMs = holdoffMs;
	PalmGuard::Reason reason = fGuard.Refuses(NowMs());
	return reason == PalmGuard::kNotRefused ? nil : PalmGuard::ReasonName(reason);
}


// the power button: pressed shortly it is the Newton's own switch (F12, as on
// the other hosts: HostWindowKey) - off, with the lock screen up, and on
// again; held two seconds newton closes
RemarkableEvent::Kind
EpaperPanel::ReadPower(void)
{
	const long long kHeldMs = 2000;
	struct input_event e;
	while (fPowerFd >= 0 && read(fPowerFd, &e, sizeof(e)) == (ssize_t) sizeof(e))
	{
		if (e.type != EV_KEY || e.code != KEY_POWER)
			continue;
		if (e.value == 1)
		{
			if (SlumberAsleep())
				return RemarkableEvent::kKeyDown;	// (at once: the tablet may have just resumed for it)
			fPowerDownAt = NowMs();
		}
		else if (e.value == 0 && fPowerDownAt != 0)
		{
			fPowerDownAt = 0;
			return RemarkableEvent::kKeyDown;
		}
	}
	if (fPowerDownAt != 0 && NowMs() - fPowerDownAt >= kHeldMs)
	{
		fPowerDownAt = 0;
		return RemarkableEvent::kClosed;
	}
	return RemarkableEvent::kNone;
}


bool
EpaperPanel::Poll(RemarkableEvent* event, long timeoutMs)
{
	event->kind = RemarkableEvent::kNone;
	event->x = event->y = event->id = 0;
	event->key = -1;
	if (fKeepFd >= 0 && fQueueCount == 0)
	{
		struct epoll_event seen[4];			// (what came before has been handled)
		epoll_wait(fKeepFd, seen, 4, 0);
	}
	for (int pass = 0; pass < 2; pass++)
	{
		fLibrary.fProcessEvents(0);			// (the library's timers: its soft ghost removal 1.5 s after an update)
		const RemarkableEvent::Kind power = ReadPower();
		if (power != RemarkableEvent::kNone)
		{
			fprintf(stderr, "[host] epaper: the power button%s\n", power == RemarkableEvent::kClosed ? " held: newton closes" : "");
			event->kind = power;
			event->key = 0x7B;				// F12
			return true;
		}
		if (ReadPen(event))
			return true;
		fFolio.Look();
		if (fFolio.Read(event))
			return true;
		ReadTouch();
		if (Queued(event))
			return true;
		if (pass == 1)
			break;
		// (soon after an update, often enough for the library's timers; with
		// no folio, every second to look for it again)
		if (NowMs() - fLastUpdate < 3000 && timeoutMs > 50)
			timeoutMs = 50;
		if (fFolio.Fd() < 0 && timeoutMs > 1000)
			timeoutMs = 1000;
		if (fPowerDownAt != 0 && timeoutMs > 100)
			timeoutMs = 100;
		struct pollfd p[5] = { { fWakeFd, POLLIN, 0 }, { fPenFd, POLLIN, 0 }, { fTouchFd, POLLIN, 0 },
							   { fPowerFd, POLLIN, 0 }, { fFolio.Fd(), POLLIN, 0 } };	// (poll passes over a -1)
		if (poll(p, 5, (int) timeoutMs) <= 0)
			return false;
		if ((p[0].revents & POLLIN) != 0)
		{
			char drained[64];
			while (read(fWakeFd, drained, sizeof(drained)) > 0)
				;
		}
	}
	return false;
}


RemarkablePanel*
NewEpaperPanel(void)
{
	return new EpaperPanel;
}
