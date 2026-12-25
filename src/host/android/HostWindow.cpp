/*
	File:		host/android/HostWindow.cpp

	Contains:	The host window (host/HostWindow.h) on an Android tablet - the
				Viwoods AiPaper Mini (docs/host-android.md).  A NativeActivity
				owns the screen: android/AndroidMain.cpp's android_main pumps
				its events on the thread the activity glue gives it and runs
				the machine on a thread of its own, so this file's two halves
				meet in the middle:

				- the display's grays drawn into the activity's ANativeWindow
				  (a render thread, woken when the Newton draws, a frame drawn only
				  when the display changed - an e-ink panel does not want
				  redrawing for nothing), each display pixel a whole number of
				  screen pixels, centred, the rest white;
				- the stylus (or a finger, or a mouse) as the pen, in eighths
				  of a display pixel (HostWindowPenDownFine and its kin,
				  host/HostKeyboard.cpp), the moves of a stroke between two
				  frames handed over from the event's history.

				No keyboard yet; sound is android/HostAudio.cpp.
*/

#include <thread>				// before anything else: a C header first upsets libc++'s locale support
#include <atomic>
#include <chrono>
#include <mutex>
#include <condition_variable>
#include <vector>
#include <algorithm>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <limits.h>
#include <math.h>
#include <pthread.h>
#include <android/native_window.h>
#include <android/bitmap.h>
#include <android/input.h>
#include <android/sensor.h>
#include <android/looper.h>
#include <android/log.h>
#include <jni.h>

#include "HostAndroid.h"
#include "power/host/HostBattery.h"
#include "hal/host/HostIdleWait.h"
#include "host/HostPenRecord.h"
#include "EinkDirect.h"

// the pen and the keyboard: C-linkage shims over hal/host/HostTablet.h
// and host/HostKeyboard.h (HostKeyboard.cpp), the Newton headers kept out
extern "C" {
void	HostWindowPenDownFine(long x8, long y8);
void	HostWindowPenMoveFine(long x8, long y8);
void	HostWindowPenUp(void);
void	HostWindowClosed(void);
void	HostWindowThreadStarted(void);
}

#define LOG(...)	__android_log_print(ANDROID_LOG_INFO, "newton", __VA_ARGS__)

static std::atomic<long>	gPositionX(LONG_MIN), gPositionY(LONG_MIN);

static std::atomic<long>	gWidth(0);			// the display's size, as the Newton has it turned now
static std::atomic<long>	gHeight(0);
// The display drawn turned (docs/host-android.md, "Turning"): a Newton turned to
// landscape by its Rotate (SetScreenOrientation) is drawn sideways on the portrait
// screen, as a MessagePad's is, so the tablet is turned to read it.  gQuarters is
// the turn, clockwise, from the display to the picture on the glass: 0, or 1 for
// the Newton's orientation 1 (landscape, the device turned to the left), 3 for 3.
// The drawing works in the picture's pixels; the display's are read through
// DisplayAt and the pen is turned back in PenAt.
static std::atomic<long>	gQuarters(0);

static inline long	PictureWidth(void)	{ return (gQuarters.load() & 1) ? gHeight.load() : gWidth.load(); }
static inline long	PictureHeight(void)	{ return (gQuarters.load() & 1) ? gWidth.load() : gHeight.load(); }
static const unsigned char*	gPixels = nullptr;

// the display's value at the picture's pixel (px, py)
static inline unsigned char
DisplayAt(long px, long py)
{
	long w = gWidth.load(), h = gHeight.load();
	switch (gQuarters.load())
	{
	case 1:		return gPixels[(h - 1 - px) * w + py];
	case 3:		return gPixels[px * w + (w - 1 - py)];
	default:	return gPixels[py * w + px];
	}
}

// the display's rectangle x0..x1, y0..y1 (inclusive): the picture's
static void
TurnRect(long* x0, long* y0, long* x1, long* y1)
{
	long w = gWidth.load(), h = gHeight.load();
	long l = *x0, t = *y0, r = *x1, b = *y1;
	switch (gQuarters.load())
	{
	case 1:		*x0 = h - 1 - b; *x1 = h - 1 - t; *y0 = l; *y1 = r;		break;
	case 3:		*x0 = t; *x1 = b; *y0 = w - 1 - r; *y1 = w - 1 - l;		break;
	default:	break;
	}
}
static std::thread*			gThread = nullptr;
static std::atomic<bool>	gStopping(false);
static std::atomic<bool>	gPenDown(false);

static unsigned char		gPalette[256 * 3];		// HostWindowSetPalette's colours
static std::atomic<int>		gPaletteVersion(0);
static std::atomic<bool>	gHasPalette(false);

// the activity's window: set and taken away by the event thread, drawn on
// by the render thread, which holds the lock while it does
static std::mutex			gWindowLock;
static ANativeWindow*		gWindow = nullptr;
static std::atomic<int>		gWindowVersion(0);		// changed with each window (or its going)

extern "C" void	HostWindowDisplayShape(long* width, long* height, long* orientation);	// host/HostOrientation.h

// where the display is on the screen: the scale in halves (2 is 1x, 5 is
// 2.5x) and the top left of the picture.  Display pixel d covers screen
// pixels [ToScreen(d), ToScreen(d + 1)) from the origin: at a half scale
// they are alternately one wider and one narrower, nearest-neighbour.
static std::atomic<long>	gHalvesNow(2), gOriginX(0), gOriginY(0);
// the scale the Screen panel chose for this start, in halves; 0: none
// (HostWindowPreferredDisplay)
static long	gStartScale = 0;

// The render thread waits rather than looks, as the reMarkable's does: the
// display is compared with its copy only once the Newton has drawn
// (HostWindowScreenChanged), and the thread is woken by that, by the pen
// going down or up, a new window, a new palette or the stop.  Looking every
// 4 ms whatever - the whole display compared 250 times a second - kept a
// tenth of a core busy with nothing changing at 438x584 on the Boox Note
// Mini C (2026-12-11), and would have kept most of one busy at 1536x2048.
// While the pen writes or the panel has a refresh pending it still looks
// every 4 ms; otherwise it waits up to kIdleWaitMs.
static std::mutex				gWakeLock;
static std::condition_variable	gWake;
static bool						gWakeAsked = false;		// (under gWakeLock)
static std::atomic<bool>		gScreenDirty(true);
const long						kBusyWaitMs = 4, kIdleWaitMs = 250;

static void
WakeRender(void)
{
	{
		std::lock_guard<std::mutex> lock(gWakeLock);
		gWakeAsked = true;
	}
	gWake.notify_one();
}

static inline long	ToScreen(long d, long halves)	{ return d * halves / 2; }
static inline long	ToDisplay(long s, long halves)	{ return s * 2 / halves; }


void
HostWindowSetPalette(const unsigned char* rgb)
{
	if (rgb != nullptr)
		memcpy(gPalette, rgb, sizeof(gPalette));
	gHasPalette.store(rgb != nullptr);
	gPaletteVersion.fetch_add(1);
	WakeRender();
}


/*------------------------------------------------------------------------------
	The event thread's half: the activity's window, and its input.
------------------------------------------------------------------------------*/

static std::atomic<bool>	gActive(false);

void
HostAndroidSetActive(bool active)
{
	gActive.store(active);
}


bool
HostAndroidActive(void)
{
	return gActive.load();
}


void
HostAndroidSetWindow(ANativeWindow* window)
{
	std::lock_guard<std::mutex> lock(gWindowLock);
	if (gWindow != nullptr)
		ANativeWindow_release(gWindow);
	gWindow = window;
	if (gWindow != nullptr)
		ANativeWindow_acquire(gWindow);
	gWindowVersion.fetch_add(1);
	WakeRender();
}


// a point of the screen as eighths of a display pixel, kept on the display
static void
PenAt(float x, float y, long* x8, long* y8)
{
	double scale = gHalvesNow.load() / 2.0;
	long px = (long) (((double) x - (double) gOriginX.load()) * 8.0 / scale);
	long py = (long) (((double) y - (double) gOriginY.load()) * 8.0 / scale);
	long maxX = PictureWidth() * 8 - 1, maxY = PictureHeight() * 8 - 1;
	px = px < 0 ? 0 : px > maxX ? maxX : px;
	py = py < 0 ? 0 : py > maxY ? maxY : py;
	// (the picture's point turned back to the display's)
	switch (gQuarters.load())
	{
	case 1:		*x8 = py; *y8 = gHeight.load() * 8 - 1 - px;	break;
	case 3:		*x8 = gWidth.load() * 8 - 1 - py; *y8 = px;		break;
	default:	*x8 = px; *y8 = py;							break;
	}
}


// Palm rejection.  A stylus is the pen; a finger is too, unless a stylus is near
// (in range, or just gone: the hand that holds it rests on the screen) or the touch is
// a palm (a large contact, or a second finger).  A finger that was writing when the
// stylus came is lifted from the page, as it would be by a real pen.
//
// A finger counts only once it has stayed down kFingerSettle: until then its points
// are held, and a touch lifted sooner is dropped.  The Boox Note Mini C's touch panel
// reports no contact size (no ABS_MT_TOUCH_MAJOR) and its pen is in range only about
// 0.1 s before and after it touches, so a hand put down a second after the pen passed
// every test - and the panel lets a resting palm through as one contact of 18 to 50 ms
// (getevent, 2026-12-11), which was a tap that moved the caret.  The Screen panel's
// "A finger is the pen" (HostWindowOption "touch") turns fingers off altogether.
static std::atomic<long long>	gStylusSeen(0);			// when a stylus last reported (ns, the event clock)
static bool						gFingerBlocked = false;	// the finger's touch, once rejected, stays so until it is lifted
static int						gPenTool = 0;			// who is writing: 0 nobody, 1 stylus, 2 finger
static const long long			kStylusQuiet = 700000000LL;
static const float				kPalmSize = 220.0f;		// a touch wider than this (pixels, about 19 mm on these tablets) is a palm, not a finger
static const long long			kFingerSettle = 80000000LL;	// a finger's touch shorter than this (ns) is a palm's blip, dropped
static std::atomic<bool>		gFingerIsPen(true);		// the Screen panel's "A finger is the pen"
// The pen's other tool: its eraser end, or a button on its side that makes it one.
// The Boox's is easily pressed without noticing, and the strokes written meanwhile
// were neither drawn nor read (2026-12-12): it writes as the pen does, unless the
// Screen panel's "The pen's eraser writes too" is off.
static std::atomic<bool>		gEraserIsPen(true);
static long long				gFingerDownAt = 0;		// when the finger held back went down; 0: none held
static std::vector<long>		gFingerHeld;			// its points meanwhile, x8 y8 pairs, the first its down

// the pen given to the Newton, and to the recording when one is being made
// (HostPenRecord.h: the Developer panel's "Log handwriting")
static void
PenGivenDown(long x8, long y8, const HostPenSample* sample = nullptr)
{
	HostPenRecordDown(x8, y8, gWidth.load(), gHeight.load(), sample);
	HostWindowPenDownFine(x8, y8);
}

static void
PenGivenMove(long x8, long y8, const HostPenSample* sample = nullptr)
{
	HostPenRecordMove(x8, y8, sample);
	HostWindowPenMoveFine(x8, y8);
}

// what the recording keeps of an event's pointer 0 besides where it is: its
// time (the event clock is CLOCK_MONOTONIC, the steady clock's, so it
// matches the traces' stamps), its pressure, tilt and orientation; history
// -1 for the event's own, else one of the points batched before it
// (nothing is read unless "Log handwriting" is on)
static const HostPenSample*
PenSampleOf(const AInputEvent* event, long history, HostPenSample* sample)
{
	if (!HostPenRecording())
		return nullptr;
	if (history < 0)
	{
		sample->ms = AMotionEvent_getEventTime(event) / 1e6;
		sample->pressure = AMotionEvent_getPressure(event, 0);
		sample->tilt = AMotionEvent_getAxisValue(event, AMOTION_EVENT_AXIS_TILT, 0);
		sample->orientation = AMotionEvent_getOrientation(event, 0);
	}
	else
	{
		sample->ms = AMotionEvent_getHistoricalEventTime(event, history) / 1e6;
		sample->pressure = AMotionEvent_getHistoricalPressure(event, 0, history);
		sample->tilt = AMotionEvent_getHistoricalAxisValue(event, AMOTION_EVENT_AXIS_TILT, 0, history);
		sample->orientation = AMotionEvent_getHistoricalOrientation(event, 0, history);
	}
	return sample;
}

static void
PenGivenUp(void)
{
	HostPenRecordUp();
	HostWindowPenUp();
}

// the finger held back delivered: its down and the moves since
static void
FingerDeliver(void)
{
	gFingerDownAt = 0;
	if (gFingerHeld.size() < 2)
		return;
	gPenTool = 2;
	gPenDown.store(true);
	WakeRender();
	PenGivenDown(gFingerHeld[0], gFingerHeld[1]);
	for (size_t i = 2; i + 1 < gFingerHeld.size(); i += 2)
		PenGivenMove(gFingerHeld[i], gFingerHeld[i + 1]);
	gFingerHeld.clear();
}

static void
PenLift(void)
{
	if (gPenDown.exchange(false))
	{
		WakeRender();
		PenGivenUp();
	}
	gPenTool = 0;
}

// ==> whether the event was taken
int
HostAndroidInput(AInputEvent* event)
{
	if (AInputEvent_getType(event) != AINPUT_EVENT_TYPE_MOTION || gPixels == nullptr)
		return 0;
	int32_t action = AMotionEvent_getAction(event) & AMOTION_EVENT_ACTION_MASK;
	int32_t tool = AMotionEvent_getToolType(event, 0);
	long long now = AMotionEvent_getEventTime(event);
	bool eraser = tool == AMOTION_EVENT_TOOL_TYPE_ERASER;
	if (eraser && !gEraserIsPen.load())
	{
		gStylusSeen.store(now);
		if (gPenTool == 1)
			PenLift();			// (it was writing: the stroke ends here)
		return 1;
	}
	bool stylus = eraser || tool == AMOTION_EVENT_TOOL_TYPE_STYLUS;
	if (stylus)
	{
		gStylusSeen.store(now);
		gFingerDownAt = 0;		// (a finger held back: dropped, the stylus has come)
		gFingerHeld.clear();
		if (gPenTool == 2)
			PenLift();			// (a finger was writing: the stylus has come)
	}
	else
	{
		if (!gFingerIsPen.load())
		{
			gFingerDownAt = 0;
			gFingerHeld.clear();
			return 1;			// (fingers off: the Screen panel)
		}
		bool stylusNear = now - gStylusSeen.load() < kStylusQuiet || gPenTool == 1;
		bool palm = AMotionEvent_getTouchMajor(event, 0) > kPalmSize || AMotionEvent_getPointerCount(event) > 1
					|| action == AMOTION_EVENT_ACTION_POINTER_DOWN;
		if (action == AMOTION_EVENT_ACTION_DOWN)
			gFingerBlocked = stylusNear || palm;
		else if (stylusNear || palm)
			gFingerBlocked = true;
		if (gFingerBlocked)
		{
			gFingerDownAt = 0;
			gFingerHeld.clear();
			if (gPenTool == 2)
				PenLift();
			if (action == AMOTION_EVENT_ACTION_UP || action == AMOTION_EVENT_ACTION_CANCEL)
				gFingerBlocked = false;
			return 1;
		}
		// a finger: held back until it has stayed down long enough
		long x8, y8;
		if (action == AMOTION_EVENT_ACTION_DOWN)
		{
			gFingerDownAt = now;
			gFingerHeld.clear();
			PenAt(AMotionEvent_getX(event, 0), AMotionEvent_getY(event, 0), &x8, &y8);
			gFingerHeld.push_back(x8);
			gFingerHeld.push_back(y8);
			return 1;
		}
		if (gFingerDownAt != 0)
		{
			if (action == AMOTION_EVENT_ACTION_MOVE)
			{
				for (size_t i = 0, n = AMotionEvent_getHistorySize(event); i < n; i++)
				{
					PenAt(AMotionEvent_getHistoricalX(event, 0, i), AMotionEvent_getHistoricalY(event, 0, i), &x8, &y8);
					gFingerHeld.push_back(x8);
					gFingerHeld.push_back(y8);
				}
				PenAt(AMotionEvent_getX(event, 0), AMotionEvent_getY(event, 0), &x8, &y8);
				gFingerHeld.push_back(x8);
				gFingerHeld.push_back(y8);
				if (now - gFingerDownAt >= kFingerSettle)
					FingerDeliver();
				return 1;
			}
			if (action == AMOTION_EVENT_ACTION_UP)
			{
				if (now - gFingerDownAt >= kFingerSettle)
				{
					FingerDeliver();	// (a tap held still: its down, then its up below)
					PenLift();
				}
				else
				{
					gFingerDownAt = 0;	// (a palm's blip)
					gFingerHeld.clear();
				}
				return 1;
			}
			if (action == AMOTION_EVENT_ACTION_CANCEL)
			{
				gFingerDownAt = 0;
				gFingerHeld.clear();
				return 1;
			}
		}
	}
	long x8, y8;
	HostPenSample sample;
	switch (action)
	{
	case AMOTION_EVENT_ACTION_DOWN:
		PenAt(AMotionEvent_getX(event, 0), AMotionEvent_getY(event, 0), &x8, &y8);
		gPenTool = stylus ? 1 : 2;
		gPenDown.store(true);
		WakeRender();
		PenGivenDown(x8, y8, PenSampleOf(event, -1, &sample));
		return 1;
	case AMOTION_EVENT_ACTION_MOVE:
		if (!gPenDown.load())
			return 1;
		// (what the pen did between two events first, so that a quick stroke keeps its shape)
		for (size_t i = 0, n = AMotionEvent_getHistorySize(event); i < n; i++)
		{
			PenAt(AMotionEvent_getHistoricalX(event, 0, i), AMotionEvent_getHistoricalY(event, 0, i), &x8, &y8);
			PenGivenMove(x8, y8, PenSampleOf(event, (long) i, &sample));
		}
		PenAt(AMotionEvent_getX(event, 0), AMotionEvent_getY(event, 0), &x8, &y8);
		PenGivenMove(x8, y8, PenSampleOf(event, -1, &sample));
		return 1;
	case AMOTION_EVENT_ACTION_UP:
	case AMOTION_EVENT_ACTION_CANCEL:
		PenLift();
		return 1;
	case AMOTION_EVENT_ACTION_HOVER_ENTER:
	case AMOTION_EVENT_ACTION_HOVER_MOVE:
		// the stylus near the glass: only recorded ("Log handwriting"),
		// the Newton is given nothing (its tablet knew no such thing)
		if (stylus && HostPenRecording())
		{
			for (size_t i = 0, n = AMotionEvent_getHistorySize(event); i < n; i++)
			{
				PenAt(AMotionEvent_getHistoricalX(event, 0, i), AMotionEvent_getHistoricalY(event, 0, i), &x8, &y8);
				HostPenRecordHover(x8, y8, gWidth.load(), gHeight.load(), PenSampleOf(event, (long) i, &sample));
			}
			PenAt(AMotionEvent_getX(event, 0), AMotionEvent_getY(event, 0), &x8, &y8);
			HostPenRecordHover(x8, y8, gWidth.load(), gHeight.load(), PenSampleOf(event, -1, &sample));
		}
		return 1;
	}
	return 1;					// (a hover: the stylus is near, noted above)
}


void
HostAndroidDestroyed(void)
{
	gStopping.store(true);
	WakeRender();
	HostWindowClosed();
}


/*------------------------------------------------------------------------------
	The render thread.
------------------------------------------------------------------------------*/

static uint32_t		gRamp[256];

static void
BuildRamp(void)
{
	for (int i = 0; i < 256; i++)
	{
		if (gHasPalette.load())
			gRamp[i] = 0xff000000u | ((uint32_t) gPalette[i * 3 + 2] << 16) | ((uint32_t) gPalette[i * 3 + 1] << 8) | gPalette[i * 3];
		else
		{
			uint32_t level = (uint32_t) (255 - i);		// the display's 0 is white, 255 black
			gRamp[i] = 0xff000000u | (level << 16) | (level << 8) | level;
		}
	}
}


// the rows [top,bottom) x [left,right) of a width x height picture of the display (RGBA)
static void
PaintRows(uint32_t* bits, long stride, long width, long height, long halves, long originX, long originY,
			long left, long top, long right, long bottom)
{
	long pictureW = PictureWidth(), pictureH = PictureHeight();
	long shownW = ToScreen(pictureW, halves) < width ? ToScreen(pictureW, halves) : width;
	long shownH = ToScreen(pictureH, halves) < height ? ToScreen(pictureH, halves) : height;
	if (left < 0) left = 0;
	if (right > width) right = width;
	if (top < 0) top = 0;
	if (bottom > height) bottom = height;
	for (long y = top; y < bottom; y++)
	{
		uint32_t* out = bits + y * stride;
		long dy = y - originY;
		if (dy < 0 || dy >= shownH)
		{
			for (long x = left; x < right; x++)
				out[x] = 0xffffffffu;
			continue;
		}
		// (a row is made once and copied to the other rows of the same display row)
		if (y > top && dy > 0 && ToDisplay(dy - 1, halves) == ToDisplay(dy, halves))
		{
			memcpy(out + left, out - stride + left, (size_t) (right - left) * sizeof(uint32_t));
			continue;
		}
		long py = ToDisplay(dy, halves);
		for (long x = left; x < right; x++)
		{
			long dx = x - originX;
			out[x] = (dx < 0 || dx >= shownW) ? 0xffffffffu : gRamp[DisplayAt(ToDisplay(dx, halves), py)];
		}
	}
}


// the display drawn into the window, nearest-neighbour, whole pixels (or,
// at a half scale the Screen panel chose, pixels alternately a screen pixel
// wider and narrower).  Only
// the part that changed is drawn (dx0..dx1, dy0..dy1 in display pixels; all
// of it when full): the full 1920x1440 picture took longer than the pen moves,
// and an e-ink panel refreshes just what the window says it touched.
static void
Draw(ANativeWindow* window, bool full, long dx0, long dy0, long dx1, long dy1)
{
	long width = ANativeWindow_getWidth(window), height = ANativeWindow_getHeight(window);
	// whole scales, as always - unless the Screen panel chose a half one,
	// whose display was made to fit it
	long pictureW = PictureWidth(), pictureH = PictureHeight();
	long halves;
	if (gStartScale % 2 != 0)
		halves = 2 * width / pictureW < 2 * height / pictureH ? 2 * width / pictureW : 2 * height / pictureH;
	else
		halves = 2 * (width / pictureW < height / pictureH ? width / pictureW : height / pictureH);
	if (halves < 2)
		halves = 2;
	long originX = (width - ToScreen(pictureW, halves)) / 2, originY = (height - ToScreen(pictureH, halves)) / 2;
	if (originX < 0) originX = 0;
	if (originY < 0) originY = 0;
	gHalvesNow.store(halves);
	gOriginX.store(originX);
	gOriginY.store(originY);

	ARect dirty;
	if (full)
		dirty = { 0, 0, (int32_t) width, (int32_t) height };
	else
		dirty = { (int32_t) (originX + ToScreen(dx0, halves)), (int32_t) (originY + ToScreen(dy0, halves)),
					 (int32_t) (originX + ToScreen(dx1 + 1, halves)), (int32_t) (originY + ToScreen(dy1 + 1, halves)) };
	ANativeWindow_Buffer buffer;
	if (ANativeWindow_lock(window, &buffer, &dirty) != 0)
		return;
	PaintRows((uint32_t*) buffer.bits, buffer.stride, width, height, halves, originX, originY,
				dirty.left, dirty.top, dirty.right, dirty.bottom);
	ANativeWindow_unlockAndPost(window);
}


// Where the panel has a driver of its own (the Supernote Manta's /dev/ebc,
// EinkDirect.h), what changed goes there at once: through the window it waits
// for Android's compositor and the panel's refresh policy, which is the lag.
// The first picture, and any change of window, still go through the window.
struct DisplayDamage
{
	bool	any = false;
	long	x0 = 0, y0 = 0, x1 = 0, y1 = 0;
	void	add(long ax0, long ay0, long ax1, long ay1)
	{
		if (!any)
			x0 = ax0, y0 = ay0, x1 = ax1, y1 = ay1, any = true;
		else
		{
			if (ax0 < x0) x0 = ax0;
			if (ay0 < y0) y0 = ay0;
			if (ax1 > x1) x1 = ax1;
			if (ay1 > y1) y1 = ay1;
		}
	}
};

static unsigned char
PanelGray(int x, int y, void*)
{
	long halves = gHalvesNow.load();
	long dx = ToDisplay(x - gOriginX.load(), halves), dy = ToDisplay(y - gOriginY.load(), halves);
	if (x < gOriginX.load() || y < gOriginY.load() || dx >= PictureWidth() || dy >= PictureHeight())
		return 255;
	return (unsigned char) ((gRamp[DisplayAt(dx, dy)] >> 8) & 0xff);
}

static bool
DirectUsable(ANativeWindow* window)
{
	static bool tried = false, opened = false;
	if (!tried)
	{
		tried = true;
		const char* off = getenv("NEWTON_EINK_DIRECT");
		opened = (off == nullptr || off[0] != '0') && EinkDirectOpen();
	}
	return opened && ANativeWindow_getWidth(window) == EinkDirectWidth() && ANativeWindow_getHeight(window) == EinkDirectHeight();
}

// ==> 0 sent, otherwise kept: busy
static int
SendDirect(const DisplayDamage& d)
{
	long halves = gHalvesNow.load();
	int left = (int) (gOriginX.load() + ToScreen(d.x0, halves)), top = (int) (gOriginY.load() + ToScreen(d.y0, halves));
	int right = (int) (gOriginX.load() + ToScreen(d.x1 + 1, halves)), bottom = (int) (gOriginY.load() + ToScreen(d.y1 + 1, halves));
	int result = EinkDirectPresent(left, top, right, bottom, PanelGray, nullptr);
	return result < 0 ? 0 : result;			// (a failure drops the damage: the window will show it at the next full draw)
}


/*------------------------------------------------------------------------------
	The Viwoods AiPaper Mini's refresh modes (tools/android/java/.../FastInk.java,
	docs/host-android.md): the window is drawn as always; the panel is told to
	refresh it FAST while the pen is down, and to clear the ghosts once the
	pen has been up a while.
------------------------------------------------------------------------------*/

static std::atomic<bool>	gDiag(false);
void HostAndroidSetDiag(bool on) { gDiag.store(on); }

static JavaVM*		gVM = nullptr;
static jobject		gActivityRef = nullptr;
static jobject		gEnote = nullptr;			// the ENoteSetting
static jobject		gSetMode = nullptr;			// its setPictureMode(int), a java.lang.reflect.Method
static bool			gInkOn = false;

// on the activity's own thread (android_main)
void
HostAndroidSetActivity(JavaVM* vm, JNIEnv* env, jobject activity)
{
	gVM = vm;
	gActivityRef = env->NewGlobalRef(activity);
}

void
HostAndroidJava(JavaVM** vm, jobject* activity)
{
	*vm = gVM;
	*activity = gActivityRef;
}

float
HostAndroidDisplayScale(long* width, long* height)
{
	long halves = gHalvesNow.load();
	if (halves < 2)
		halves = 2;
	*width = gWidth.load() * halves / 2;
	*height = gHeight.load() * halves / 2;
	return (float) halves / 2;
}

struct JavaThread			// the current thread in the VM, for as long as this lives
{
	JNIEnv*		env = nullptr;
	bool		attached = false;
	JavaThread()
	{
		if (gVM != nullptr && gVM->GetEnv((void**) &env, JNI_VERSION_1_6) != JNI_OK)
		{
			// (attached under its own name: with none the VM renames the
			// thread "Thread-N", and top -H loses nt-render)
			char name[16] = "";
			pthread_getname_np(pthread_self(), name, sizeof(name));
			JavaVMAttachArgs args = { JNI_VERSION_1_6, name[0] != 0 ? name : nullptr, nullptr };
			attached = gVM->AttachCurrentThread(&env, &args) == JNI_OK;
		}
	}
	~JavaThread() { if (attached) gVM->DetachCurrentThread(); }
};

/*------------------------------------------------------------------------------
	The microphone's permission (HostAudio.cpp).  RECORD_AUDIO is in the
	manifest, but the user has to be asked while the program runs; the answer
	is not told to a NativeActivity (that takes Java code of its own), so it is
	looked for with HostAndroidMayRecord.
------------------------------------------------------------------------------*/

static const char*	kRecordPermission = "android.permission.RECORD_AUDIO";

// whether a call into Java threw (logged, and forgotten)
static bool
JavaThrew(JNIEnv* env, const char* what)
{
	if (!env->ExceptionCheck())
		return false;
	env->ExceptionClear();
	LOG("[host] Android: %s failed", what);
	return true;
}

bool
HostAndroidHasMicrophone(void)
{
	JavaThread t;
	JNIEnv* env = t.env;
	if (env == nullptr || gActivityRef == nullptr)
		return false;
	jmethodID getManager = env->GetMethodID(env->GetObjectClass(gActivityRef), "getPackageManager", "()Landroid/content/pm/PackageManager;");
	jobject manager = env->CallObjectMethod(gActivityRef, getManager);
	if (JavaThrew(env, "getPackageManager") || manager == nullptr)
		return false;
	jmethodID hasFeature = env->GetMethodID(env->GetObjectClass(manager), "hasSystemFeature", "(Ljava/lang/String;)Z");
	jboolean has = env->CallBooleanMethod(manager, hasFeature, env->NewStringUTF("android.hardware.microphone"));
	return !JavaThrew(env, "hasSystemFeature") && has;
}

bool
HostAndroidMayRecord(void)
{
	JavaThread t;
	JNIEnv* env = t.env;
	if (env == nullptr || gActivityRef == nullptr)
		return false;
	jmethodID check = env->GetMethodID(env->GetObjectClass(gActivityRef), "checkSelfPermission", "(Ljava/lang/String;)I");
	jint answer = env->CallIntMethod(gActivityRef, check, env->NewStringUTF(kRecordPermission));
	return !JavaThrew(env, "checkSelfPermission") && answer == 0;		// PackageManager.PERMISSION_GRANTED
}

void
HostAndroidAskToRecord(void)
{
	JavaThread t;
	JNIEnv* env = t.env;
	if (env == nullptr || gActivityRef == nullptr)
		return;
	jobjectArray permissions = env->NewObjectArray(1, env->FindClass("java/lang/String"), env->NewStringUTF(kRecordPermission));
	jmethodID request = env->GetMethodID(env->GetObjectClass(gActivityRef), "requestPermissions", "([Ljava/lang/String;I)V");
	env->CallVoidMethod(gActivityRef, request, permissions, (jint) 1);
	JavaThrew(env, "requestPermissions");
}

/*------------------------------------------------------------------------------
	The tablet's battery (power/host/HostBattery.h; docs/host-android.md, "The
	battery").  An application may not read /sys/class/power_supply, so it is
	the system's ACTION_BATTERY_CHANGED, a sticky broadcast: registering no
	receiver for it answers the last one sent.  No permission is needed.
------------------------------------------------------------------------------*/

static jint
IntentInt(JNIEnv* env, jobject intent, const char* name, jint otherwise)
{
	jmethodID getInt = env->GetMethodID(env->GetObjectClass(intent), "getIntExtra", "(Ljava/lang/String;I)I");
	jint value = env->CallIntMethod(intent, getInt, env->NewStringUTF(name), otherwise);
	return JavaThrew(env, "getIntExtra") ? otherwise : value;
}

static bool
AskBattery(JNIEnv* env, HostBatteryReading* reading)
{
	jclass filterClass = env->FindClass("android/content/IntentFilter");
	jobject filter = env->NewObject(filterClass, env->GetMethodID(filterClass, "<init>", "(Ljava/lang/String;)V"),
									env->NewStringUTF("android.intent.action.BATTERY_CHANGED"));
	jmethodID registerReceiver = env->GetMethodID(env->GetObjectClass(gActivityRef), "registerReceiver",
		"(Landroid/content/BroadcastReceiver;Landroid/content/IntentFilter;)Landroid/content/Intent;");
	jobject intent = env->CallObjectMethod(gActivityRef, registerReceiver, (jobject) nullptr, filter);
	if (JavaThrew(env, "registerReceiver") || intent == nullptr)
		return false;
	jint level = IntentInt(env, intent, "level", -1);
	jint scale = IntentInt(env, intent, "scale", 100);
	if (level < 0 || scale <= 0)
		return false;
	reading->percent = std::min(100L, (long) level * 100 / scale);
	reading->mains = IntentInt(env, intent, "plugged", 0) != 0 ? 1 : 0;
	jint status = IntentInt(env, intent, "status", 1);					// BatteryManager.BATTERY_STATUS_...
	if (status == 2)													// CHARGING
		reading->charge = kHostBatteryCharging;
	else if (reading->mains == 1 && (status == 4 || status == 5))		// NOT_CHARGING (held where it is), FULL
		reading->charge = kHostBatteryFull;
	jint millivolts = IntentInt(env, intent, "voltage", 0);
	if (millivolts > 0)
		reading->millivolts = millivolts;
	jint tenths = IntentInt(env, intent, "temperature", INT_MIN);
	if (tenths != INT_MIN)
		reading->tenthsCelsius = tenths;
	return true;
}

static std::mutex			gBatteryLock;
static std::chrono::steady_clock::time_point	gBatteryAsked;
static bool					gBatteryKnown = false;
static HostBatteryReading	gBatteryLast;

// the battery asked for, unless the last answer is younger than that; `changed`
// whether it differs from the one before
static bool
BatteryNow(HostBatteryReading* reading, std::chrono::milliseconds age, bool* changed)
{
	*changed = false;
	std::lock_guard<std::mutex> hold(gBatteryLock);
	auto now = std::chrono::steady_clock::now();
	if (gBatteryKnown && now - gBatteryAsked < age)
	{
		*reading = gBatteryLast;
		return true;
	}
	JavaThread t;
	JNIEnv* env = t.env;
	if (env == nullptr || gActivityRef == nullptr || env->PushLocalFrame(32) != 0)
		return false;
	bool present = AskBattery(env, reading);
	env->PopLocalFrame(nullptr);
	if (!present)
		return false;
	*changed = !gBatteryKnown || gBatteryLast.percent != reading->percent || gBatteryLast.mains != reading->mains || gBatteryLast.charge != reading->charge;
	if (*changed)
		LOG("[host] battery: %ld%%, %s, %s", reading->percent, reading->mains == 1 ? "plugged in" : "not plugged in",
			reading->charge == kHostBatteryCharging ? "charging" : reading->charge == kHostBatteryFull ? "full" : "discharging");
	gBatteryKnown = true;
	gBatteryAsked = now;
	gBatteryLast = *reading;
	return true;
}

// (a HostBatterySource: the reading comes cleared.  Each asking is a call to
// the system; the watcher below asks every second, and its answer will do)
bool
HostAndroidBattery(HostBatteryReading* reading)
{
	bool changed;
	return BatteryNow(reading, std::chrono::milliseconds(2000), &changed);
}

// A change looked for once a second and told to the Newton at once.  Its own
// gauge looks every ten seconds, and off the mains the Boox suspends the whole
// tablet three seconds after the last touch: unplugged, the gauge went on
// saying "Adapter" until somebody had used the tablet for ten seconds more.
// (Suspended, this thread is too; it costs nothing then.)
static std::thread*				gBatteryThread = nullptr;
static std::mutex				gBatteryStopLock;
static std::condition_variable	gBatteryStopCond;
static bool						gBatteryStop = false;

static void
BatteryThread(void)
{
	pthread_setname_np(pthread_self(), "nt-battery");
	JavaThread attached;			// (for the thread's life, rather than at each asking)
	unsigned long long suspended = HostSuspendedNanoseconds();
	std::unique_lock<std::mutex> hold(gBatteryStopLock);
	while (!gBatteryStopCond.wait_for(hold, std::chrono::seconds(1), [] { return gBatteryStop; }))
	{
		// back from a suspend: the idle task's wait was reckoned without it, so
		// it is woken to look at the time again (an alarm that came due meanwhile)
		unsigned long long now = HostSuspendedNanoseconds();
		if (now - suspended >= 1000000000ULL)
		{
			suspended = now;
			HostIdleWake();
		}
		HostBatteryReading reading = { 100, kHostBatteryUnknown, kHostBatteryUnknown, kHostBatteryUnknown, -1, kHostBatteryDischarging };
		bool changed;
		if (BatteryNow(&reading, std::chrono::milliseconds(0), &changed) && changed)
			HostBatteryChanged();
	}
}

static void
StartBattery(void)
{
	if (gBatteryThread != nullptr)
		return;
	gBatteryStop = false;
	gBatteryThread = new std::thread(BatteryThread);
}

static void
StopBattery(void)
{
	if (gBatteryThread == nullptr)
		return;
	{
		std::lock_guard<std::mutex> hold(gBatteryStopLock);
		gBatteryStop = true;
	}
	gBatteryStopCond.notify_all();
	gBatteryThread->join();
	delete gBatteryThread;
	gBatteryThread = nullptr;
}

/*------------------------------------------------------------------------------
	Turning with the tablet (the Screen panel's "Turn with the tablet",
	HostWindowOption "followTilt"; docs/host-android.md, "Turning").  The app
	stays portrait (the manifest; the system's own rotation, which would put
	the portrait app on a landscape screen, is best turned off), and a thread
	of its own reads the accelerometer five times a second while the setting
	is on and the activity is in front.  The device held on its side for half
	a second asks the Newton to turn, as AppLoad's rotation does on a
	reMarkable (HostWindowDeviceRotation, host/HostOrientation.h); held
	upright again, to turn back.  Flat on a table, or upside down, asks
	nothing - the Newton stays as it is.

	The accelerometer reads +g along the way that is up, in the device's
	axes (x to the right, y to the top, held portrait): upright y is about
	+9.8; turned a quarter to the left (its top to the left) x is; to the
	right, -x.
------------------------------------------------------------------------------*/

static std::atomic<bool>	gFollowTilt(false);
static std::atomic<bool>	gPaused(false);
static std::thread*			gTiltThread = nullptr;
static const long			kHostRotationUprightA = 0, kHostRotationLeftA = 1, kHostRotationRightA = 2;	// (host/HostOrientation.h's)

extern "C" void	HostWindowDeviceRotation(long rotation);	// host/HostOrientation.h

// how the device is held from one reading: a kHostRotation, or -1 (flat,
// upside down, or between two: not clear enough to turn for)
static long
HeldFrom(float x, float y, float z)
{
	(void) z;
	const float kClear = 6.5f;					// m/s2: about 40 degrees past the diagonal
	if (y > kClear && y > fabsf(x))
		return kHostRotationUprightA;
	if (x > kClear && x > fabsf(y))
		return kHostRotationLeftA;
	if (-x > kClear && -x > fabsf(y))
		return kHostRotationRightA;
	return -1;
}

static void
TiltThread(void)
{
	pthread_setname_np(pthread_self(), "nt-tilt");
	ALooper* looper = ALooper_prepare(0);
	ASensorManager* manager = ASensorManager_getInstanceForPackage("com.matthiasm.newtonre");
	const ASensor* sensor = manager != nullptr ? ASensorManager_getDefaultSensor(manager, ASENSOR_TYPE_ACCELEROMETER) : nullptr;
	if (sensor == nullptr)
	{
		LOG("no accelerometer: the Newton does not turn with the tablet");
		return;
	}
	ASensorEventQueue* queue = ASensorManager_createEventQueue(manager, looper, 1, nullptr, nullptr);
	bool enabled = false;
	long held = -1, asked = -1;
	auto heldSince = std::chrono::steady_clock::now();
	while (!gStopping.load())
	{
		bool want = gFollowTilt.load() && !gPaused.load();
		if (want != enabled)
		{
			if (want)
			{
				ASensorEventQueue_enableSensor(queue, sensor);
				ASensorEventQueue_setEventRate(queue, sensor, 200000);	// (microseconds: five a second)
				asked = -1;						// (ask again for how it is held now)
			}
			else
				ASensorEventQueue_disableSensor(queue, sensor);
			enabled = want;
		}
		ALooper_pollOnce(enabled ? 250 : 500, nullptr, nullptr, nullptr);
		ASensorEvent events[8];
		ssize_t n;
		while ((n = ASensorEventQueue_getEvents(queue, events, 8)) > 0)
			for (ssize_t i = 0; i < n; i++)
			{
				long now = HeldFrom(events[i].acceleration.x, events[i].acceleration.y, events[i].acceleration.z);
				if (now != held)
				{
					held = now;
					heldSince = std::chrono::steady_clock::now();
				}
			}
		if (enabled && held >= 0 && held != asked
		 && std::chrono::steady_clock::now() - heldSince >= std::chrono::milliseconds(500))
		{
			asked = held;
			LOG("the tablet held %s: the Newton turned to match", held == kHostRotationLeftA ? "to the left" : held == kHostRotationRightA ? "to the right" : "upright");
			HostWindowDeviceRotation(held);
		}
	}
	if (enabled)
		ASensorEventQueue_disableSensor(queue, sensor);
	ASensorManager_destroyEventQueue(manager, queue);
}

static void
StartTilt(void)
{
	if (gTiltThread == nullptr)
		gTiltThread = new std::thread(TiltThread);
}


void
HostAndroidPaused(bool paused)
{
	gPaused.store(paused);		// (the accelerometer off while the activity is behind another)
}

enum { kInkFast = 4, kInkReading = 3, kInkClear = 17 };

// cls.getMethod(name, types) ==> a java.lang.reflect.Method or nil.  The vendor's API is called
// as java reflection does (the types of its arguments are all that is known of it), but from
// here: an APK with Java code of its own makes Play Protect warn, one with only a library does not
static jobject
FindMethod(JNIEnv* env, jclass cls, const char* name, jobjectArray types)
{
	jmethodID getMethod = env->GetMethodID(env->FindClass("java/lang/Class"), "getMethod", "(Ljava/lang/String;[Ljava/lang/Class;)Ljava/lang/reflect/Method;");
	jstring jname = env->NewStringUTF(name);
	jobject method = env->CallObjectMethod(cls, getMethod, jname, types);
	if (env->ExceptionCheck())
	{
		env->ExceptionClear();
		return nullptr;
	}
	return method;
}

static jobject
Invoke(JNIEnv* env, jobject method, jobject target, jobjectArray args)
{
	jmethodID invoke = env->GetMethodID(env->FindClass("java/lang/reflect/Method"), "invoke", "(Ljava/lang/Object;[Ljava/lang/Object;)Ljava/lang/Object;");
	jobject result = env->CallObjectMethod(method, invoke, target, args);
	if (env->ExceptionCheck())
	{
		env->ExceptionClear();
		return nullptr;
	}
	return result;
}

static void
InkOpen(void)
{
	static bool tried = false;
	if (tried || gVM == nullptr)
		return;
	tried = true;
	const char* off = getenv("NEWTON_FAST_INK");
	if (off != nullptr && off[0] == '0')
		return;
	JavaThread t;
	JNIEnv* env = t.env;
	if (env == nullptr)
		return;
	jclass classClass = env->FindClass("java/lang/Class");
	jclass enote = env->FindClass("android/os/enote/ENoteSetting");
	if (env->ExceptionCheck() || enote == nullptr)
	{
		// (a native thread sees the system's classes only: the activity's loader may see more)
		env->ExceptionClear();
		jclass activityClass = env->GetObjectClass(gActivityRef);
		jobject loader = env->CallObjectMethod(gActivityRef, env->GetMethodID(activityClass, "getClassLoader", "()Ljava/lang/ClassLoader;"));
		jclass loaderClass = env->GetObjectClass(loader);
		enote = (jclass) env->CallObjectMethod(loader, env->GetMethodID(loaderClass, "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;"),
												env->NewStringUTF("android.os.enote.ENoteSetting"));
		if (env->ExceptionCheck() || enote == nullptr)
		{
			env->ExceptionClear();
			return;				// (not the Viwoods)
		}
	}
	jobjectArray none = env->NewObjectArray(0, env->FindClass("java/lang/Object"), nullptr);
	jobjectArray noTypes = env->NewObjectArray(0, classClass, nullptr);
	jobject getInstance = FindMethod(env, enote, "getInstance", noTypes);
	jobject instance = getInstance ? Invoke(env, getInstance, nullptr, none) : nullptr;
	if (instance == nullptr)
		return;
	gEnote = env->NewGlobalRef(instance);

	// setApplicationContext(Context)
	jclass activityClass = env->GetObjectClass(gActivityRef);
	jobject context = env->CallObjectMethod(gActivityRef, env->GetMethodID(activityClass, "getApplicationContext", "()Landroid/content/Context;"));
	jobjectArray contextType = env->NewObjectArray(1, classClass, env->FindClass("android/content/Context"));
	jobject setContext = FindMethod(env, enote, "setApplicationContext", contextType);
	if (setContext == nullptr)
		return;
	jobjectArray contextArg = env->NewObjectArray(1, env->FindClass("java/lang/Object"), context);
	Invoke(env, setContext, gEnote, contextArg);
	// initWriting(), then the mode setter
	jobject init = FindMethod(env, enote, "initWriting", noTypes);
	if (init != nullptr)
		Invoke(env, init, gEnote, none);
	jclass integer = env->FindClass("java/lang/Integer");
	jobject intClass = env->GetStaticObjectField(integer, env->GetStaticFieldID(integer, "TYPE", "Ljava/lang/Class;"));
	// the system's own pen stroke (shown while the pen is down): a pen, as thin as the Newton's ink,
	// so that the real ink replaces it without a jump.  The widths are in the API's own units (a guess).
	{
		jclass object = env->FindClass("java/lang/Object");
		jmethodID valueOf = env->GetStaticMethodID(integer, "valueOf", "(I)Ljava/lang/Integer;");
		const char* widthText = getenv("NEWTON_PEN_WIDTH");
		int widthMin = 2, widthMax = 5;
		if (widthText != nullptr)
			sscanf(widthText, "%d,%d", &widthMin, &widthMax);
		for (int pass = 0; pass < 2; pass++)
		{
			jobjectArray types = env->NewObjectArray(pass == 0 ? 1 : 2, classClass, (jobject) intClass);
			jobject method = FindMethod(env, enote, pass == 0 ? "setAutoDrawToolType" : "setAutoDrawPenWidthRange", types);
			if (method == nullptr)
				continue;
			jobjectArray args = env->NewObjectArray(pass == 0 ? 1 : 2, object, nullptr);
			env->SetObjectArrayElement(args, 0, env->CallStaticObjectMethod(integer, valueOf, (jint) (pass == 0 ? 2 : widthMin)));
			if (pass == 1)
				env->SetObjectArrayElement(args, 1, env->CallStaticObjectMethod(integer, valueOf, (jint) widthMax));
			Invoke(env, method, gEnote, args);
		}
	}
	jobjectArray intType = env->NewObjectArray(1, classClass, (jobject) intClass);
	jobject setMode = FindMethod(env, enote, "setPictureMode", intType);
	if (setMode == nullptr)
		return;
	gSetMode = env->NewGlobalRef(setMode);
	gInkOn = true;
	LOG("fast ink: on");
}

static void
InkMode(int mode)
{
	if (!gInkOn)
		return;
	JavaThread t;
	JNIEnv* env = t.env;
	if (env == nullptr)
		return;
	jclass integer = env->FindClass("java/lang/Integer");
	jobject value = env->CallStaticObjectMethod(integer, env->GetStaticMethodID(integer, "valueOf", "(I)Ljava/lang/Integer;"), (jint) mode);
	jobjectArray args = env->NewObjectArray(1, env->FindClass("java/lang/Object"), value);
	Invoke(env, gSetMode, gEnote, args);
}


/*------------------------------------------------------------------------------
	The writing overlay of the same API (the --overlay APK): while the pen is
	down the display's dark pixels that changed go into a transparent Bitmap that
	the system shows over the screen at once (renderWriting); the window is
	redrawn when the pen has been up a moment.  (A first try that put the whole
	picture into the Bitmap ghosted badly.)
------------------------------------------------------------------------------*/

static std::atomic<bool>	gOverlayWanted(false);
void HostAndroidSetOverlay(bool on) { gOverlayWanted.store(on); }

static jobject		gOvBitmap = nullptr;
static jobject		gOvSetBitmap = nullptr, gOvStart = nullptr, gOvEnd = nullptr, gOvRender = nullptr;
static bool			gOverlayOn = false;
static jclass		gRectClass = nullptr;
static jmethodID	gRectInit = nullptr;

static void
OverlayOpen(ANativeWindow* window)
{
	static bool tried = false;
	if (tried || !gOverlayWanted.load() || !gInkOn)
		return;
	tried = true;
	JavaThread t;
	JNIEnv* env = t.env;
	if (env == nullptr)
		return;
	jclass classClass = env->FindClass("java/lang/Class");
	jclass enote = env->GetObjectClass(gEnote);
	jclass bitmapClass = env->FindClass("android/graphics/Bitmap");
	jclass configClass = env->FindClass("android/graphics/Bitmap$Config");
	jobject config = env->GetStaticObjectField(configClass, env->GetStaticFieldID(configClass, "ARGB_8888", "Landroid/graphics/Bitmap$Config;"));
	jobject bitmap = env->CallStaticObjectMethod(bitmapClass,
		env->GetStaticMethodID(bitmapClass, "createBitmap", "(IILandroid/graphics/Bitmap$Config;)Landroid/graphics/Bitmap;"),
		(jint) ANativeWindow_getWidth(window), (jint) ANativeWindow_getHeight(window), config);
	if (env->ExceptionCheck() || bitmap == nullptr)
	{
		env->ExceptionClear();
		return;
	}
	jclass integer = env->FindClass("java/lang/Integer"), boolean = env->FindClass("java/lang/Boolean");
	jobject intType = env->GetStaticObjectField(integer, env->GetStaticFieldID(integer, "TYPE", "Ljava/lang/Class;"));
	jobject boolType = env->GetStaticObjectField(boolean, env->GetStaticFieldID(boolean, "TYPE", "Ljava/lang/Class;"));
	jclass rect = env->FindClass("android/graphics/Rect");
	jobjectArray noTypes = env->NewObjectArray(0, classClass, nullptr);
	jobjectArray bitmapTypes = env->NewObjectArray(4, classClass, nullptr);
	env->SetObjectArrayElement(bitmapTypes, 0, bitmapClass);
	for (int i = 1; i < 4; i++)
		env->SetObjectArrayElement(bitmapTypes, i, intType);
	jobjectArray rectType = env->NewObjectArray(1, classClass, rect);
	jobjectArray boolTypes = env->NewObjectArray(1, classClass, nullptr);
	env->SetObjectArrayElement(boolTypes, 0, boolType);
	jobjectArray intTypes = env->NewObjectArray(1, classClass, nullptr);
	env->SetObjectArrayElement(intTypes, 0, intType);
	jobject setBitmap = FindMethod(env, enote, "setWritingJavaBitmap", bitmapTypes);
	jobject start = FindMethod(env, enote, "onWritingStart", noTypes);
	jobject end = FindMethod(env, enote, "onWritingEnd", noTypes);
	jobject render = FindMethod(env, enote, "renderWriting", rectType);
	jobject enable = FindMethod(env, enote, "setWritingEnabled", boolTypes);
	jobject delay = FindMethod(env, enote, "setRenderWritingDelayCount", intTypes);
	if (!setBitmap || !start || !end || !render || !enable)
	{
		LOG("overlay: a method is missing");
		return;
	}
	jclass object = env->FindClass("java/lang/Object");
	if (delay != nullptr)
	{
		jobject zero = env->CallStaticObjectMethod(integer, env->GetStaticMethodID(integer, "valueOf", "(I)Ljava/lang/Integer;"), (jint) 0);
		Invoke(env, delay, gEnote, env->NewObjectArray(1, object, zero));
	}
	jobject yes = env->CallStaticObjectMethod(boolean, env->GetStaticMethodID(boolean, "valueOf", "(Z)Ljava/lang/Boolean;"), (jboolean) JNI_TRUE);
	Invoke(env, enable, gEnote, env->NewObjectArray(1, object, yes));
	gOvBitmap = env->NewGlobalRef(bitmap);
	gOvSetBitmap = env->NewGlobalRef(setBitmap);
	gOvStart = env->NewGlobalRef(start);
	gOvEnd = env->NewGlobalRef(end);
	gOvRender = env->NewGlobalRef(render);
	gRectClass = (jclass) env->NewGlobalRef(rect);
	gRectInit = env->GetMethodID(gRectClass, "<init>", "(IIII)V");
	gOverlayOn = true;
	LOG("fast ink: overlay on");
}

static void
OverlayStart(void)
{
	JavaThread t;
	JNIEnv* env = t.env;
	if (env == nullptr)
		return;
	jclass integer = env->FindClass("java/lang/Integer");
	jmethodID valueOf = env->GetStaticMethodID(integer, "valueOf", "(I)Ljava/lang/Integer;");
	jobjectArray args = env->NewObjectArray(4, env->FindClass("java/lang/Object"), nullptr);
	env->SetObjectArrayElement(args, 0, gOvBitmap);
	for (int i = 1; i < 4; i++)
		env->SetObjectArrayElement(args, i, env->CallStaticObjectMethod(integer, valueOf, (jint) 0));
	Invoke(env, gOvSetBitmap, gEnote, args);
	Invoke(env, gOvStart, gEnote, env->NewObjectArray(0, env->FindClass("java/lang/Object"), nullptr));
}

static void
OverlayEnd(void)
{
	JavaThread t;
	if (t.env != nullptr)
		Invoke(t.env, gOvEnd, gEnote, t.env->NewObjectArray(0, t.env->FindClass("java/lang/Object"), nullptr));
}

// a rectangle of the display: its dark pixels into the Bitmap (the rest transparent), then shown
static void
OverlayPut(ANativeWindow* window, long x0, long y0, long x1, long y1)
{
	JavaThread t;
	JNIEnv* env = t.env;
	if (env == nullptr)
		return;
	AndroidBitmapInfo info;
	void* bits = nullptr;
	if (AndroidBitmap_getInfo(env, gOvBitmap, &info) != 0 || AndroidBitmap_lockPixels(env, gOvBitmap, &bits) != 0)
		return;
	long width = ANativeWindow_getWidth(window), height = ANativeWindow_getHeight(window);
	long halves = gHalvesNow.load(), ox = gOriginX.load(), oy = gOriginY.load(), pad = 2;
	long left = ox + ToScreen(x0, halves) - pad, top = oy + ToScreen(y0, halves) - pad;
	long right = ox + ToScreen(x1 + 1, halves) + pad, bottom = oy + ToScreen(y1 + 1, halves) + pad;
	if (left < 0) left = 0;
	if (top < 0) top = 0;
	if (right > width) right = width;
	if (bottom > height) bottom = height;
	if ((long) info.width == width && (long) info.height == height)
	{
		uint32_t* base = (uint32_t*) bits;
		long stride = info.stride / 4;
		PaintRows(base, stride, width, height, halves, ox, oy, left, top, right, bottom);
		for (long y = top; y < bottom; y++)
			for (long x = left; x < right; x++)
			{
				uint32_t& p = base[y * stride + x];
				p = (p & 0xff) < 128 ? 0xff000000u : 0u;
			}
	}
	AndroidBitmap_unlockPixels(env, gOvBitmap);
	jobject rect = env->NewObject(gRectClass, gRectInit, (jint) left, (jint) top, (jint) right, (jint) bottom);
	Invoke(env, gOvRender, gEnote, env->NewObjectArray(1, env->FindClass("java/lang/Object"), rect));
}


static void
RenderThread(void)
{
	pthread_setname_np(pthread_self(), "nt-render");		// (top -H tells it from the tasks)
	std::vector<unsigned char> shadow((size_t) (gWidth * gHeight), 0);
	std::vector<unsigned char> rowNow((size_t) (gWidth > gHeight ? gWidth : gHeight));	// (a row, however the display is turned)
	bool haveShadow = false;
	int windowVersion = -1, paletteVersion = -1;
	bool direct = false;
	DisplayDamage pending;
	bool penWas = false, ghosts = false, inkStroke = false;
	DisplayDamage held;
	auto penUpAt = std::chrono::steady_clock::now();
	BuildRamp();
	while (!gStopping.load())
	{
		{
			// woken when there is something to do; every 4 ms while the pen
			// writes or a refresh is pending (the ghost clearing, the overlay)
			bool busy = penWas || ghosts || inkStroke || held.any || pending.any;
			std::unique_lock<std::mutex> wake(gWakeLock);
			gWake.wait_for(wake, std::chrono::milliseconds(busy ? kBusyWaitMs : kIdleWaitMs),
						   [] { return gWakeAsked || gScreenDirty.load() || gStopping.load(); });
			gWakeAsked = false;
		}
		if (gStopping.load())
			break;
		std::lock_guard<std::mutex> lock(gWindowLock);
		if (gWindow == nullptr)
		{
			windowVersion = -1;
			continue;
		}
		bool full = false;
		if (windowVersion != gWindowVersion.load())
		{
			windowVersion = gWindowVersion.load();
			ANativeWindow_setBuffersGeometry(gWindow, 0, 0, 1 /* WINDOW_FORMAT_RGBA_8888 */);
			full = true;
		}
		if (paletteVersion != gPaletteVersion.load())
		{
			paletteVersion = gPaletteVersion.load();
			BuildRamp();
			full = true;
		}
		// the display turned (the Newton's Rotate): drawn sideways, all of it again
		{
			long w = 0, h = 0, orientation = 0;
			HostWindowDisplayShape(&w, &h, &orientation);
			long quarters = w > h ? (orientation == 3 ? 3 : 1) : 0;
			if (w > 0 && h > 0 && w * h == (long) shadow.size()
			 && (w != gWidth.load() || h != gHeight.load() || quarters != gQuarters.load()))
			{
				gWidth.store(w);
				gHeight.store(h);
				gQuarters.store(quarters);
				std::fill(shadow.begin(), shadow.end(), 0);
				haveShadow = false;
				full = true;
				LOG("the display %ldx%ld (orientation %ld): drawn turned %ld quarters", w, h, orientation, quarters);
			}
		}
		// what changed: the rows and columns the pixels differ in (looked
		// for only when the Newton has drawn since the last look)
		long x0 = gWidth, x1 = -1, y0 = gHeight, y1 = -1;
		bool drawn = gScreenDirty.exchange(false) || full || !haveShadow;
		for (long y = 0; drawn && y < gHeight; y++)
		{
			// (the Newton may be drawing in the row meanwhile: a copy is
			// looked at, or a pixel changed back after the memcmp left the
			// two loops nothing to stop at - a crash on the Boox, 2026-12-21)
			const unsigned char* now = rowNow.data();
			unsigned char* was = shadow.data() + y * gWidth;
			memcpy(rowNow.data(), gPixels + y * gWidth, (size_t) gWidth);
			if (memcmp(was, now, (size_t) gWidth) == 0)
				continue;
			long first = 0, last = gWidth - 1;
			while (was[first] == now[first]) first++;
			while (was[last] == now[last]) last--;
			if (first < x0) x0 = first;
			if (last > x1) x1 = last;
			if (y < y0) y0 = y;
			y1 = y;
			memcpy(was, now, (size_t) gWidth);
		}
		if (x1 >= 0)
			TurnRect(&x0, &y0, &x1, &y1);		// (from here on the picture's pixels)
		if (!haveShadow)
		{
			haveShadow = true;
			full = true;
		}
		// the panel's refresh: fast while the pen writes, a clearing refresh when it has rested
		bool penNow = gPenDown.load();
		if (penNow != penWas)
		{
			penWas = penNow;
			InkMode(penNow ? kInkFast : kInkReading);
			if (penNow)
				ghosts = true;
			else
				penUpAt = std::chrono::steady_clock::now();
		}
		if (ghosts && !penNow && std::chrono::steady_clock::now() - penUpAt > std::chrono::milliseconds(1200))
		{
			ghosts = false;
			InkMode(kInkClear);
			Draw(gWindow, true, 0, 0, 0, 0);
			InkMode(kInkReading);
		}
		if (!full && !direct && gOverlayOn && (penNow || inkStroke))
		{
			// the overlay shows the pen's changes at once; the window is caught up afterwards
			if (penNow && !inkStroke)
			{
				OverlayStart();
				inkStroke = true;
			}
			if (x1 >= 0)
			{
				OverlayPut(gWindow, x0, y0, x1, y1);
				held.add(x0, y0, x1, y1);
			}
			if (!penNow)
			{
				OverlayEnd();
				inkStroke = false;
			}
			continue;
		}
		if (held.any && !penNow && (x1 >= 0 || std::chrono::steady_clock::now() - penUpAt > std::chrono::milliseconds(500)))
		{
			if (x1 >= 0)
				held.add(x0, y0, x1, y1);
			x0 = held.x0, y0 = held.y0, x1 = held.x1, y1 = held.y1;
			held.any = false;
		}
		if (!full && direct && (x1 >= 0 || pending.any))
		{
			// (the damage kept from a busy panel, and now's)
			if (x1 >= 0)
				pending.add(x0, y0, x1, y1);
			if (SendDirect(pending) == 0)
				pending.any = false;
		}
		else if (full || x1 >= 0)
		{
			Draw(gWindow, full, x0, y0, x1, y1);
			if (full)
			{
				direct = DirectUsable(gWindow);
				if (!direct)
				{
					InkOpen();
					OverlayOpen(gWindow);
				}
			}
		}
	}
}


/*------------------------------------------------------------------------------
	host/HostWindow.h
------------------------------------------------------------------------------*/

bool
HostWindowStart(long width, long height, const unsigned char* pixels, const char* title, long scale)
{
	(void) title;
	(void) scale;
	if (!HostAndroidActive())
		return false;			// (not run as the activity: the world runs without a window)
	gWidth = width;
	gHeight = height;
	gPixels = pixels;
	gStopping.store(false);
	StartBattery();
	// the activity's window comes with its first APP_CMD_INIT_WINDOW; wait for it a while
	for (int i = 0; i < 10000; i++)
	{
		{
			std::lock_guard<std::mutex> lock(gWindowLock);
			if (gWindow != nullptr)
				break;
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	}
	if (gDiag.load() && gVM != nullptr)
	{
		std::lock_guard<std::mutex> lock(gWindowLock);
		if (gWindow != nullptr)
			HostAndroidDiagnose(gVM, gWindow);
	}
	gThread = new std::thread(RenderThread);
	LOG("window up: display %ldx%ld", width, height);
	return true;
}


void
HostWindowPostPen(long x, long y, int what)
{
	if (what == 0)
	{
		gPenDown.store(true);
		WakeRender();
		HostWindowPenDownFine(x * 8, y * 8);
	}
	else if (what == 1)
		HostWindowPenMoveFine(x * 8, y * 8);
	else
	{
		gPenDown.store(false);
		WakeRender();
		HostWindowPenUp();
	}
}


bool
HostWindowPosition(long* x, long* y)
{
	(void) x;
	(void) y;
	return false;				// (the activity fills the screen)
}


void
HostWindowSetPosition(long x, long y)
{
	(void) x;
	(void) y;
}


void
HostWindowStop(void)
{
	gStopping.store(true);
	WakeRender();
	if (gThread != nullptr)
	{
		gThread->join();
		delete gThread;
		gThread = nullptr;
	}
	StopBattery();
	if (gTiltThread != nullptr)
	{
		gTiltThread->join();
		delete gTiltThread;
		gTiltThread = nullptr;
	}
}


// The Host panel's "Screen (next start)" (host/HostSettings.cpp): the
// activity's window over a scale of 1 to 4 in half steps (gStartScale is in
// halves: 2 to 8; the reMarkable's are whole), or the
// MessagePad's own 320 x 480 (--display as it is) when none is chosen.  The
// window's size is the activity's full-screen window's, so it is waited for
// when asked before the window has come (the settings are read before the
// display is made).


// the activity's window's size, portrait (the manifest locks it so);
// ==> false when newton is not the activity or no window came
static bool
PanelSize(long* width, long* height)
{
	if (!HostAndroidActive())
		return false;
	for (int i = 0; i < 10000; i++)
	{
		{
			std::lock_guard<std::mutex> lock(gWindowLock);
			if (gWindow != nullptr)
			{
				long w = ANativeWindow_getWidth(gWindow), h = ANativeWindow_getHeight(gWindow);
				if (w <= 0 || h <= 0)
					return false;
				*width = w < h ? w : h;
				*height = w < h ? h : w;
				return true;
			}
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	}
	return false;
}


void
HostWindowPreferredDisplay(long* width, long* height)
{
	long panelWidth, panelHeight;
	if (gStartScale >= 2 && gStartScale <= 8 && PanelSize(&panelWidth, &panelHeight))
	{
		*width = (panelWidth * 2 / gStartScale) & ~1L;
		*height = (panelHeight * 2 / gStartScale) & ~1L;
		LOG("the display %ldx%ld: the window's %ldx%ld at %ld.%ldx (the Screen panel)",
			*width, *height, panelWidth, panelHeight, gStartScale / 2, gStartScale % 2 * 5);
	}
	else
		gStartScale = 0;
}


bool
HostWindowOption(const char* name, long* value)
{
	long panelWidth, panelHeight;
	if (strcmp(name, "panelWidth") == 0 || strcmp(name, "panelHeight") == 0)
	{
		if (!PanelSize(&panelWidth, &panelHeight))
			return false;
		*value = strcmp(name, "panelWidth") == 0 ? panelWidth : panelHeight;
		return true;
	}
	if (strcmp(name, "scale") == 0 && HostAndroidActive())
		{ *value = gStartScale >= 2 ? gStartScale : gHalvesNow.load(); return true; }
	if (strcmp(name, "scaleUnit") == 0)
		{ *value = 2; return true; }			// (scales in halves)
	if (strcmp(name, "followTilt") == 0 && HostAndroidActive())
		{ *value = gFollowTilt.load() ? 1 : 0; return true; }
	if (strcmp(name, "touch") == 0 && HostAndroidActive())
		{ *value = gFingerIsPen.load() ? 1 : 0; return true; }
	if (strcmp(name, "eraser") == 0 && HostAndroidActive())
		{ *value = gEraserIsPen.load() ? 1 : 0; return true; }
	if (strcmp(name, "messagePadScreen") == 0)
		{ *value = 1; return true; }			// (the size newton starts at unless one is chosen)
	return false;
}


bool
HostWindowSetOption(const char* name, long value)
{
	if (strcmp(name, "startScale") == 0)
	{
		gStartScale = value;					// (before the window starts: HostWindowPreferredDisplay)
		return true;
	}
	if (strcmp(name, "followTilt") == 0)
	{
		gFollowTilt.store(value != 0);
		if (value != 0)
			StartTilt();
		return true;
	}
	if (strcmp(name, "touch") == 0)
	{
		gFingerIsPen.store(value != 0);			// (from the Newton's task: the input thread reads it)
		return true;
	}
	if (strcmp(name, "eraser") == 0)
	{
		gEraserIsPen.store(value != 0);			// (as above)
		return true;
	}
	return false;
}


// the window runs on threads of its own: the machine is simply run
int
HostWindowRunMachine(int (*machine)(void), bool windowed)
{
	(void) windowed;
	return machine();
}


bool
HostWindowOwnsProcess(void)
{
	return false;
}


// (the window looks at the display every frame: a change needs no telling)
void
HostWindowScreenChanged(void)
{
	if (!gScreenDirty.exchange(true))
		WakeRender();
}
