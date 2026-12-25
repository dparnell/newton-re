/*
	File:		host/remarkable/HostWindow.cpp

	Contains:	The host's "window" on a reMarkable tablet (HostWindow.h):
				the whole e-ink panel, or as much of it as the Newton's
				display fills at a whole-number scale, with the pen as the
				pen, the type folio and AppLoad's keyboard as the keys and
				the power button as the Newton's power switch.  The panel
				is reached through host/remarkable/Panel.h - AppLoad's qtfb
				on the Paper Pro - docs/host-remarkable.md.

	E-ink is not a monitor: every update costs a refresh of the glass, a
	flashing one to be rid of ghosts.  So where the other windows copy the
	whole display thirty times a second, this one keeps the grays it last
	sent, sends only the rectangle that changed since, and picks the
	waveform for it:

	  - while the pen is down, the fastest (kRefreshInk), so live ink
	    follows the pen - black and white is all ink needs;
	  - otherwise the ordinary gray one (kRefreshUI), no flash;
	  - and once the pen has been up and the screen still for a while
	    (NEWTON_RM_SETTLE ms, 600), whatever was drawn in the fast waveform
	    is sent again in the gray one, so a stroke's grays come back; after
	    enough of the screen has changed (NEWTON_RM_FULL screens' worth,
	    4; 0 never) a full, flashing refresh clears the ghosts.

	The scale: --scale n if it is more than 1, else the largest that fits
	the panel (the Newton's 320 x 480 at four times on the Paper Pro's
	1620 x 2160; --display 540x720 fills it at three).  Touch is ignored
	(the palm rests on the glass) unless NEWTON_RM_TOUCH=pen makes a
	finger the pen.
*/

#include <thread>				// before anything else: a C header first upsets libc++'s locale support
#include <atomic>
#include <chrono>
#include "HostWindow.h"
#include "Panel.h"
#include "PanelTurn.h"
#include "ChangedRects.h"
#include "Folio.h"
#include "GhostCleaner.h"
#include "Slumber.h"
#include "HostPasswordForm.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <limits.h>
#include <signal.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <algorithm>
#include <vector>

// the pen and the keyboard: C-linkage shims over hal/host/HostTablet.h
// and host/HostKeyboard.h (HostKeyboard.cpp), the Newton headers kept out
extern "C" {
void	HostWindowPenDown(long x, long y);
void	HostWindowPenMove(long x, long y);
void	HostWindowPenUp(void);
void	HostWindowPenDownFine(long x8, long y8);		// eighths of a display pixel
void	HostWindowPenMoveFine(long x8, long y8);
void	HostWindowCalibrated8(long x8, long y8, long* cx8, long* cy8);	// the pen calibration applied (HostTablet.h)
void	HostWindowKeepPenSamples(void);						// HostTabletKeepSamples
int		HostWindowNextPenSample(long* x8, long* y8, int* starts);	// HostTabletNextSample
int		HostWindowInkPen(void);								// the live ink's pen size (0: none)
int		HostWindowInkSpans(long fromH, long fromV, long toH, long toV, long pen, long width, long height,
						   long* damaged, void (*span)(long y, long a, long b, void* context), void* context);	// InkerLineSpans
void	HostWindowKey(long virtualKey, int down);
void	HostWindowClosed(void);
void	HostWindowThreadStarted(void);
void	HostWindowDeviceRotation(long rotation);		// host/HostOrientation.h
void	HostWindowDisplayShape(long* width, long* height, long* orientation);
}

#define nil 0

static long					gWidth = 0;			// the display's size, as it is turned now
static long					gHeight = 0;
static PanelTurn			gTurn = { 0, 0, 0, 1 };	// how it goes onto the panel's image (PanelTurn.h)
static const unsigned char*	gPixels = nil;
static long					gScale = 1;
static std::thread*			gThread = nil;
static std::atomic<bool>	gPenDown(false);
static std::atomic<bool>	gStopping(false);
static std::atomic<bool>	gStarted(false);
static std::atomic<bool>	gFailed(false);
static RemarkablePanel*		gPanel = nil;
static std::atomic<int>		gSnapshotsAsked(0);	// SIGUSR2: the display written out as a PGM

// the settings the Host preferences panel changes while newton runs
// (HostWindowSetOption): a finger as the pen (NEWTON_RM_TOUCH=off at
// start: not), the ink's waveform, the Marker read directly, and a
// flashing redraw of everything asked for
static std::atomic<bool>	gTouchIsPen(getenv("NEWTON_RM_TOUCH") == nil || strcmp(getenv("NEWTON_RM_TOUCH"), "off") != 0);
// the ink's waveform: 0 fast (the default), 1 the pen's (qtfb ufast: quicker,
// more ghosting), 2 gray (the UI waveform for everything: slowest, cleanest),
// 3 and 4 the pen's while something is being written and, once the pen has
// rested, fast or gray, what was written sent again in it;
// -1 until the window has started (NEWTON_RM_WAVEFORM, NEWTON_RM_INK_MODE)
static std::atomic<int>		gWaveform(-1);
// a panel with a waveform for each update: how what is not ink is drawn -
// 0 in the quality waveform, 1 a large change with a flash over it, which
// leaves no ghosts, 2 everything but the writing in the animation's, the
// quickest, not only what has grays (NEWTON_RM_WINDOWS).  Once only, either way: quick and
// then clean was tried, and the second drawing was seen
static std::atomic<int>		gWindows(getenv("NEWTON_RM_WINDOWS") != nil ? atoi(getenv("NEWTON_RM_WINDOWS")) : 0);
// and how long the pen rests before what was written is tidied (ms,
// NEWTON_RM_INK_REST)
static std::atomic<long>	gInkRest(getenv("NEWTON_RM_INK_REST") != nil ? atol(getenv("NEWTON_RM_INK_REST")) : 500);
// the Newton's own animations (off, a window is shown once, when it is
// drawn), and a button turning black under a quick tap
static std::atomic<bool>	gAnimations(getenv("NEWTON_RM_ANIMATIONS") != nil && atoi(getenv("NEWTON_RM_ANIMATIONS")) != 0);
static std::atomic<bool>	gTapShown(getenv("NEWTON_RM_TAP_SHOWN") != nil && atoi(getenv("NEWTON_RM_TAP_SHOWN")) != 0);
static std::atomic<bool>	gLocked(false);		// the lock screen is up (newton.cpp's lock hook)
static bool					gSleeps = false;		// the tablet sleeps when the Newton does (Slumber.h)
static std::atomic<int>		gDirectPenAsked(-1);	// -1 nothing asked, else 0/1 for the window's thread to give the panel
static long					gStartScale = 0;		// the scale asked for at start (the Host panel's Screen size, kept beside the store): the display the panel's size over it
static std::atomic<bool>	gClearAsked(false);
// with the ink in the pen's waveform, the ghosts cleared once the screen has
// been still so long (ms, 0 never: GhostCleaner.h)
static std::atomic<long>	gCleanAfter(getenv("NEWTON_RM_CLEAN_AFTER") != nil ? atol(getenv("NEWTON_RM_CLEAN_AFTER")) : (long) kGhostAfter);

// The window waits rather than looks: the display is looked at for changes
// only once the Newton has drawn (HostWindowScreenChanged sets gScreenDirty
// and, the first time since the window last looked, writes a byte to the
// wake pipe, which the panel's poll waits on beside the pen and AppLoad's
// socket), and a setting, a signal or the stop wakes it too.  Looking every
// frame whatever - a whole 810x1080 display compared thirty times a second
// - kept a fifth of a core busy with nothing changing (docs/host-remarkable.md,
// "Battery life").  With nothing to do it waits up to kIdleWaitMs.
static std::atomic<bool>	gScreenDirty(true);
static int					gWakePipe[2] = { -1, -1 };
const long					kIdleWaitMs = 5000;

// (from any thread, and from a signal handler: write is safe there)
static void
WakeWindow(void)
{
	if (gWakePipe[1] >= 0)
	{
		char c = 1;
		ssize_t written = write(gWakePipe[1], &c, 1);
		(void) written;						// (full: it is awake already)
	}
}


void
HostWindowScreenChanged(void)
{
	if (!gScreenDirty.exchange(true))
		WakeWindow();
}


/*------------------------------------------------------------------------------
	What the window can say about itself, for working on a tablet one cannot
	watch from the desk (docs/host-remarkable.md):

	  kill -USR2 <newton>      the display as it is, written as
	                           $NEWTON_RM_SNAPDIR/panel-N.pgm (default: the
	                           working directory) - what newton handed the panel;
	                           and the glass, panel-N-glass.pgm: the panel's
	                           image at its own size, the pen's line and the ink
	                           held while writing in it
	  NEWTON_RM_TRACE=1        each update (waveform, rectangle) and, for each
	                           stroke, how many pen events came, how fast, and
	                           how long from a pen event to the update that
	                           showed its ink went out (newton's share of the
	                           ink's latency; the panel's own comes after)
------------------------------------------------------------------------------*/

static void
SnapshotSignal(int)
{
	gSnapshotsAsked.fetch_add(1);
	WakeWindow();
}

// AppLoad ends an application with SIGTERM: the run is ended as a closed
// window ends it, so the stores are flushed
static std::atomic<bool>	gTerminateAsked(false);

static void
TerminateSignal(int)
{
	gTerminateAsked.store(true);
	WakeWindow();
}

static void
WriteSnapshot(const unsigned char* pixels)
{
	static int sNumber = 0;
	const char* dir = getenv("NEWTON_RM_SNAPDIR");
	char path[512];
	snprintf(path, sizeof(path), "%s/panel-%d.pgm", dir != nil ? dir : ".", ++sNumber);
	FILE* f = fopen(path, "wb");
	if (f == nil)
		return;
	fprintf(f, "P5\n%ld %ld\n255\n", gWidth, gHeight);
	for (long i = 0; i < gWidth * gHeight; i++)
		fputc(255 - pixels[i], f);			// (the display's 0 is white; a PGM's 255 is)
	fclose(f);
	fprintf(stderr, "[host] reMarkable: wrote %s\n", path);
	// and the glass: the panel's image, the pen's line and the ink held
	// while writing in it, as shown (panel-N-glass.pgm, the panel's pixels)
	if (gPanel == nil || gPanel->Pixels() == nil)
		return;
	snprintf(path, sizeof(path), "%s/panel-%d-glass.pgm", dir != nil ? dir : ".", sNumber);
	f = fopen(path, "wb");
	if (f == nil)
		return;
	const long width = gTurn.ImageWidth(), height = gTurn.ImageHeight();
	const uint16_t* image = gPanel->Pixels();
	const long rowWords = gPanel->RowWords();
	fprintf(f, "P5\n%ld %ld\n255\n", width, height);
	std::vector<unsigned char> row(width);
	for (long y = 0; y < height; y++)
	{
		for (long x = 0; x < width; x++)
			row[x] = (unsigned char) (((image[y * rowWords + x] >> 5) & 63) * 255 / 63);	// (RGB565's green)
		fwrite(row.data(), 1, width, f);
	}
	fclose(f);
	fprintf(stderr, "[host] reMarkable: wrote %s\n", path);
}

typedef std::chrono::steady_clock Clock;

static double
Ms(Clock::duration d)
{
	return std::chrono::duration<double, std::milli>(d).count();
}

// What went to the panel, counted for NEWTON_RM_TRACE's minute-by-minute
// summary: how many updates of each kind, how many covered (nearly) the
// whole display, how often the waveform asked for changed, how many
// flashing full refreshes, and how many updates the pen overlay sent.
struct PanelCounts
{
	long	fUpdates[4] = { 0, 0, 0, 0 };	// by RemarkableRefresh
	long	fWholeScreen = 0;
	long	fModeChanges = 0;
	long	fFullRefreshes = 0;
	long	fCleaned = 0;				// of those, the ghosts cleared at a pause (GhostCleaner.h)
	long	fOverlay = 0;
	long	fStrokes = 0;
	long	fInkOnGlass = 0;			// the Newton's ink not sent: the pen's line had put all of it there
	long	fTouchPen = 0;				// touches that were the pen
	long	fTouchRefusedWindow = 0;	// refused: the Marker down or just up, a second finger
	long	fTouchRefusedGuard = 0;		// refused: the Marker in range, a palm (PalmGuard.h)
	int		fLastMode = -1;
	long long	fChangedSent = 0;		// display pixels sent for what changed (ChangedRects.h)
	long long	fChangedBounding = 0;	// what one rectangle round each frame's changes would have sent
	long	fChangedFrames = 0, fChangedRects = 0;

	void	Changed(long rects, long sent, long bounding)
	{
		fChangedFrames++;
		fChangedRects += rects;
		fChangedSent += sent;
		fChangedBounding += bounding;
	}

	void	Count(int how, long area, long whole)
	{
		fUpdates[how]++;
		if (area * 10 >= whole * 9)
			fWholeScreen++;
		if (how == kRefreshContent && area * 10 >= whole * 9)
			fFullRefreshes++;
		if (how != fLastMode)
		{
			if (fLastMode >= 0)
				fModeChanges++;
			fLastMode = how;
		}
	}
	void	Report(double seconds)
	{
		fprintf(stderr, "[rm] %.0f s: updates ink %ld ui %ld quick %ld content %ld, whole-screen %ld, waveform changes %ld, full refreshes %ld (%ld at a pause), pen overlay %ld, strokes %ld, ink already on the glass %ld\n",
				seconds, fUpdates[0], fUpdates[1], fUpdates[2], fUpdates[3], fWholeScreen, fModeChanges, fFullRefreshes, fCleaned, fOverlay, fStrokes, fInkOnGlass);
		fprintf(stderr, "[rm] %.0f s: touches the pen %ld, refused %ld (the Marker down or just up, a second finger) and %ld (the Marker in range, a palm)\n",
				seconds, fTouchPen, fTouchRefusedWindow, fTouchRefusedGuard);
		if (fChangedFrames > 0)
			fprintf(stderr, "[rm] %.0f s: changes in %ld frames as %ld rectangles, %lld display pixels sent where one rectangle a frame would have sent %lld (%.0f%%)\n",
					seconds, fChangedFrames, fChangedRects, fChangedSent, fChangedBounding,
					fChangedBounding > 0 ? 100.0 * (double) fChangedSent / (double) fChangedBounding : 100.0);
	}
};

struct StrokeTrace
{
	bool				fOn = false;
	Clock::time_point	fDown, fPending;
	bool				fHasPending = false;
	long				fEvents = 0, fUpdates = 0;
	std::vector<double>	fLatency;

	void	PenEvent(bool down)
	{
		if (!fOn) return;
		Clock::time_point now = Clock::now();
		if (down) { fDown = now; fEvents = 0; fUpdates = 0; fLatency.clear(); }
		fEvents++;
		if (!fHasPending) { fPending = now; fHasPending = true; }
	}
	void	Updated(const char* how, long l, long t, long r, long b)
	{
		if (!fOn) return;
		Clock::time_point now = Clock::now();
		if (fHasPending)
		{
			double ms = Ms(now - fPending);
			fLatency.push_back(ms);
			fUpdates++;
			fHasPending = false;
			fprintf(stderr, "[rm] update %s %ld,%ld %ldx%ld, %.1f ms after the pen\n", how, l, t, r - l, b - t, ms);
		}
		else
			fprintf(stderr, "[rm] update %s %ld,%ld %ldx%ld\n", how, l, t, r - l, b - t);
	}
	void	PenUp(void)
	{
		if (!fOn) return;
		double seconds = Ms(Clock::now() - fDown) / 1000.0;
		std::vector<double> v = fLatency;
		std::sort(v.begin(), v.end());
		fprintf(stderr, "[rm] stroke: %.2f s, %ld pen events (%.0f a second), %ld ink updates; pen to update %s",
				seconds, fEvents, seconds > 0 ? fEvents / seconds : 0.0, fUpdates, v.empty() ? "-\n" : "");
		if (!v.empty())
			fprintf(stderr, "min %.1f median %.1f max %.1f ms\n", v.front(), v[v.size() / 2], v.back());
		fHasPending = false;
	}
};


static long
EnvLong(const char* name, long otherwise)
{
	const char* value = getenv(name);
	return value != nil && *value != 0 ? strtol(value, nil, 0) : otherwise;
}


// the display's gray (0 white .. 255 black) as an RGB565 gray
static inline uint16_t
PanelGray(unsigned char level)
{
	unsigned l = 255u - level;
	return (uint16_t) (((l >> 3) << 11) | ((l >> 2) << 5) | (l >> 3));
}


// A colour screen's palette (HostWindowSetPalette, qd/Colour.h): each of
// the display's values as an RGB565 colour - the Paper Pro's panel is a
// colour one (E Ink Gallery 3).  Without one, each value its gray.
static uint16_t				gPanelColour[256];
static std::atomic<bool>	gHasPalette(false);

void
HostWindowSetPalette(const unsigned char* rgb)
{
	for (int i = 0; i < 256; i++)
		gPanelColour[i] = rgb == nil ? PanelGray((unsigned char) i)
						: (uint16_t) (((rgb[i * 3] >> 3) << 11) | ((rgb[i * 3 + 1] >> 2) << 5) | (rgb[i * 3 + 2] >> 3));
	gHasPalette.store(rgb != nil);
}


static inline uint16_t
PanelPixel(unsigned char value)
{
	return gHasPalette.load(std::memory_order_relaxed) ? gPanelColour[value] : PanelGray(value);
}


// what the panel's image holds in the display's rectangle: nothing but black
// and white (0), grays too (1), or colours (2)
static int
GraysIn(long left, long top, long right, long bottom)
{
	const uint16_t* image = gPanel->Pixels();
	long rowWords = gPanel->RowWords();
	int found = 0;
	for (long y = top; y < bottom; y++)
		for (long x = left; x < right; x++)
		{
			long X = x * gScale, Y = y * gScale;
			if (gTurn.quarters != 0)
				gTurn.Pixel(x, y, &X, &Y);
			uint16_t p = image[Y * rowWords + X];
			if (p == 0 || p == 0xFFFF)
				continue;
			int r = p >> 11, g = (p >> 6) & 31, b = p & 31;
			if (abs(r - g) > 1 || abs(g - b) > 1)
				return 2;
			found = 1;
		}
	return found;
}


// the display's rectangle [left, right) x [top, bottom) into the panel's
// image, each pixel scale by scale, turned as gTurn says
static void
PaintRect(const unsigned char* pixels, long left, long top, long right, long bottom)
{
	uint16_t* image = gPanel->Pixels();
	long rowWords = gPanel->RowWords();
	if (gTurn.quarters != 0)
	{
		for (long y = top; y < bottom; y++)
		{
			const unsigned char* row = pixels + y * gWidth;
			for (long x = left; x < right; x++)
			{
				uint16_t pixel = PanelPixel(row[x]);
				long X, Y;
				gTurn.Pixel(x, y, &X, &Y);
				for (long j = 0; j < gScale; j++)
					for (long i = 0; i < gScale; i++)
						image[(Y + j) * rowWords + X + i] = pixel;
			}
		}
		return;
	}
	for (long y = top; y < bottom; y++)
	{
		const unsigned char* row = pixels + y * gWidth;
		uint16_t* out = image + (y * gScale) * rowWords;
		for (long x = left; x < right; x++)
		{
			uint16_t pixel = PanelPixel(row[x]);
			uint16_t* at = out + x * gScale;
			for (long i = 0; i < gScale; i++)
				at[i] = pixel;
		}
		for (long i = 1; i < gScale; i++)
			memcpy(out + i * rowWords + left * gScale, out + left * gScale, (size_t) ((right - left) * gScale) * sizeof(uint16_t));
	}
}


// the most rectangles a frame's changes are sent as (ChangedRects.h)
enum { kChangedRectsSent = 8 };


// The same, but only what is darker than the image already is: ink is added
// and nothing taken away (a panel with a waveform for each update, while
// something is being written).  ==> false when nothing went darker, else
// the display pixels that did, bounded in (*l, *t, *r, *b): only those are
// to go to the glass.  The pen's line has put most of the ink there already
// (the pen overlay, from the samples), and an update over dots whose own update is still
// under way left them paler at its edge - a line, a gap, a line, until the
// writing was tidied (2026-12-20: gone with the line off)
static bool
PaintInk(const unsigned char* pixels, long left, long top, long right, long bottom,
		 long* l, long* t, long* r, long* b)
{
	uint16_t* image = gPanel->Pixels();
	long rowWords = gPanel->RowWords();
	*l = right; *t = bottom; *r = left; *b = top;
	for (long y = top; y < bottom; y++)
		for (long x = left; x < right; x++)
		{
			uint16_t pixel = PanelPixel(pixels[y * gWidth + x]);
			long X, Y;
			gTurn.Pixel(x, y, &X, &Y);
			bool darker = false;
			for (long j = 0; j < gScale; j++)
				for (long i = 0; i < gScale; i++)
				{
					uint16_t& at = image[(Y + j) * rowWords + X + i];
					if (pixel < at)
					{
						at = pixel;
						darker = true;
					}
				}
			if (darker)
			{
				if (x < *l) *l = x;
				if (y < *t) *t = y;
				if (x + 1 > *r) *r = x + 1;
				if (y + 1 > *b) *b = y + 1;
			}
		}
	return *r > *l;
}


static void
Union(long* l, long* t, long* r, long* b, long left, long top, long right, long bottom)
{
	if (*r <= *l)
	{
		*l = left; *t = top; *r = right; *b = bottom;
		return;
	}
	if (left < *l) *l = left;
	if (top < *t) *t = top;
	if (right > *r) *r = right;
	if (bottom > *b) *b = bottom;
}


// The pen overlay's point for a pen event at (x8, y8) (the display's
// eighths): where the Newton will put its ink - the pen calibration (Align
// Pen) applied, as the tablet driver applies it to each sample - in the
// image's pixels.  The event's own place was used before: with a store's
// calibration even a per cent off the factory's, the overlay and the
// Newton's ink, the same at the left, lay apart by ten of the Move's dots at
// the right, the overlay staying until the writing was tidied - every
// stroke drawn twice (2026-12-18).
static void
OverlayPoint(long x8, long y8, long* X, long* Y)
{
	long cx8, cy8;
	HostWindowCalibrated8(x8, y8, &cx8, &cy8);
	if (cx8 < 0) cx8 = 0;
	if (cy8 < 0) cy8 = 0;
	if (cx8 > gWidth * 8 - 1) cx8 = gWidth * 8 - 1;
	if (cy8 > gHeight * 8 - 1) cy8 = gHeight * 8 - 1;
	gTurn.ImagePoint8(cx8, cy8, X, Y);
}


// The turn for the display's shape now and the way the device is held
// (gRotation: AppLoad's).  ==> whether it changed since the last time
static std::atomic<long>	gRotation(0);
static long					gTurnRotation = -1, gTurnOrientation = -1;

static bool
UpdateTurn(long imageWidth, long imageHeight, bool flip)
{
	long width = 0, height = 0, orientation = 0;
	HostWindowDisplayShape(&width, &height, &orientation);
	if (width <= 0 || height <= 0)
		{ width = gWidth; height = gHeight; }		// (no display yet: as it was given)
	long rotation = gRotation.load();
	if (width == gWidth && height == gHeight && rotation == gTurnRotation && orientation == gTurnOrientation)
		return false;
	PanelTurn turn = { PanelTurnQuarters(rotation, width > height, imageWidth > imageHeight, orientation, flip), width, height, gScale };
	if (turn.ImageWidth() != imageWidth || turn.ImageHeight() != imageHeight)
		turn.quarters = (turn.quarters + 1) & 3;	// (a display that started landscape: whichever way fits)
	if (turn.ImageWidth() != imageWidth || turn.ImageHeight() != imageHeight)
		return false;								// (the buffer being remade: not yet)
	gWidth = width;
	gHeight = height;
	gTurn = turn;
	gTurnRotation = rotation;
	gTurnOrientation = orientation;
	fprintf(stderr, "[host] reMarkable: the display %ld x %ld (orientation %ld), the device held %ld: turned %ld quarters\n",
			width, height, orientation, rotation, turn.quarters);
	return true;
}


static void
WindowThread(void)
{
	// this thread is none of the machine's: it must never make a Newton
	// system call (host/HostKeyboard.cpp, kernel/host/TaskRuntime.h)
	HostWindowThreadStarted();

	long imageWidth = gWidth * gScale, imageHeight = gHeight * gScale;
	if (!gPanel->Open(imageWidth, imageHeight))
	{
		delete gPanel;
		gPanel = nil;
		gFailed.store(true);
		gStarted.store(true);
		return;
	}
	long originX, originY;
	gPanel->Origin(&originX, &originY);
	fprintf(stderr, "[host] reMarkable: the display at %ld x on %s, %ld x %ld at %ld,%ld\n",
			gScale, gPanel->Name(), imageWidth, imageHeight, originX, originY);
	gStarted.store(true);

	// The waveforms (docs/host-remarkable.md, "Lag and full-screen
	// redraws"): NEWTON_RM_WAVEFORM=fast (the default) sends everything in
	// the fast black-and-white waveform and never changes it - AppLoad sets
	// the waveform on its whole window, so each change can redraw all of
	// it; =ui everything in the gray one; =switch the first version's way,
	// fast with the pen down and gray otherwise, the fast areas sent again
	// in gray once the pen has rested (NEWTON_RM_SETTLE ms).  A flashing
	// full refresh only every NEWTON_RM_FULL screens' worth of change (0, the
	// default: never - AppLoad's five-finger tap does one by hand).
	// (the Host preferences panel's "Ink waveform" changes it while newton
	// runs: gWaveform - fast, pen or gray; switch stays an environment
	// setting)
	const char* waveform = getenv("NEWTON_RM_WAVEFORM");
	enum { kWaveFast, kWaveUI, kWaveSwitch } policy = kWaveFast;
	if (waveform != nil && strcmp(waveform, "ui") == 0)
		policy = kWaveUI;
	else if (waveform != nil && strcmp(waveform, "switch") == 0)
		policy = kWaveSwitch;
	// 3 and 4: whether the pen's waveform is the one in use, and when it is
	// to be given up (NEWTON_RM_PEN_REST ms after the pen lifts)
	bool writing = false;
	auto restAt = std::chrono::steady_clock::now();
	const long restMs = EnvLong("NEWTON_RM_PEN_REST", 700);
	// a panel with a waveform for each update: 4's way (the pen's for the
	// ink, the quality one for everything else and for the writing once the
	// pen has rested), and what takes ink away is never sent in the pen's
	const bool eachUpdates = gPanel->EachUpdatesWaveform();
	if (eachUpdates)
		policy = kWaveFast;
	int waveformShown = eachUpdates ? 4 : policy == kWaveUI ? 2 : gPanel->PenInk() ? 1 : 0;
	gWaveform.store(waveformShown);
	const long settleMs = EnvLong("NEWTON_RM_SETTLE", 600);
	const long fullScreens = EnvLong("NEWTON_RM_FULL", 0);
	// the pen overlay (NEWTON_RM_PEN_OVERLAY, on by default): the pen's
	// line drawn on the panel by the window itself, from the pen events, the
	// moment they come - the Newton's own live ink follows 50 ms behind (the
	// ROM's inker draws on a 50 ms idler) and replaces it; what the Newton
	// did not ink (a drag on a button) is put back from its display once the
	// pen has been up NEWTON_RM_OVERLAY_HOLD ms
	const bool overlay = EnvLong("NEWTON_RM_PEN_OVERLAY", 1) != 0;
	if (overlay)
		HostWindowKeepPenSamples();
	// NEWTON_RM_PENLOG=<file>: every pen event the Newton is given, as
	// "milliseconds what x y" in display pixels (what 0 down, 1 move, 2 up),
	// for host/HostPenReplay.h to play back on another host
	FILE* penLog = getenv("NEWTON_RM_PENLOG") != nil ? fopen(getenv("NEWTON_RM_PENLOG"), "w") : nil;
	bool penLogging = false;		// the stroke is in it: not one made while a password's form is open (HostPasswordForm.h)
	const bool wholePixels = EnvLong("NEWTON_RM_PEN_WHOLE", 0) != 0;
	const long overlayHoldMs = EnvLong("NEWTON_RM_OVERLAY_HOLD", 400);
	// touch (NEWTON_RM_TOUCH: on by default, =off to ignore it): one finger
	// is the pen, a tap or a drag, as on a MessagePad's resistive glass.
	// The hand rests on the glass while the Marker writes, so a touch counts
	// only with the Marker away - not down, and not within
	// NEWTON_RM_TOUCH_HOLDOFF ms (800) of its last event - and a second
	// finger ends the first one's stroke and is ignored until every finger
	// is off the glass (a palm, or two fingers that were not meant as a tap);
	// nor while the Marker hovers in range or a palm-sized contact rests on
	// the glass, or the hold-off after (the panel reads both from the
	// devices: PalmGuard.h)
	// (whether a touch counts at all is gTouchIsPen, which the Host
	// preferences panel changes while newton runs)
	const long touchHoldoffMs = EnvLong("NEWTON_RM_TOUCH_HOLDOFF", 800);
	// NEWTON_RM_TURN_FLIP=1: the sideways turns the other way round
	// (PanelTurn.h), should the picture come out upside down in landscape
	const bool turnFlip = EnvLong("NEWTON_RM_TURN_FLIP", 0) != 0;
	const long frameMs = EnvLong("NEWTON_RM_FRAME", 33);		// the pace with the pen up
	const long inkFrameMs = EnvLong("NEWTON_RM_INK_FRAME", 8);	// and down: live ink is drawn as fast as it can be sent
	StrokeTrace trace;
	trace.fOn = getenv("NEWTON_RM_TRACE") != nil;
	PanelCounts counts;
	auto started = std::chrono::steady_clock::now();
	auto lastReport = started;
	if (penLog != nil)
		// (the clock the recognisers' traces are stamped with: recognition/RecogTrace.h)
		fprintf(stderr, "[rm] the pen log's 0 is the host clock's %.0f ms\n",
				std::chrono::duration<double, std::milli>(started.time_since_epoch()).count());
	auto send = [&](long left, long top, long right, long bottom, RemarkableRefresh how)
	{
		gPanel->Update(left, top, right, bottom, how);
		counts.Count(how, (right - left) * (bottom - top), imageWidth * imageHeight);
	};
	// a rectangle of the display, sent where it is on the panel
	auto sendDisplay = [&](long left, long top, long right, long bottom, RemarkableRefresh how)
	{
		long L, T, R, B;
		gTurn.Rect(left, top, right, bottom, &L, &T, &R, &B);
		send(L, T, R, B, how);
	};
	// the overlay's state: the last point drawn (panel pixels), whether the
	// stroke has moved far enough to draw, what it has drawn, when to undo it
	long penX = 0, penY = 0, penDownX = 0, penDownY = 0;
	bool penDrawing = false;
	// the line itself is drawn from the Newton's samples (HostTabletNextSample):
	// whether this touch of the pen is to have it (it has moved, the screen
	// is not locked), and the points not drawn yet - the last drawn first
	bool lineWanted = false;
	std::vector<std::pair<long, long>> linePoints;
	long ovL = 0, ovT = 0, ovR = 0, ovB = 0;	// display pixels
	auto ovRestoreAt = started;
	bool ovPending = false;
	// what has changed since the ghosts were last cleared
	GhostCleaner cleaner;
	auto nowMs = [&]() { return (long long) Ms(std::chrono::steady_clock::now() - started); };
	static const char* kHow[] = { "ink", "ui", "gray", "content" };
	// painted from the display, ==> the waveform an ordinary change of it
	// wants.  On a panel with one for each update, grays - the ones that
	// come and the ones that go - in the animation's: the quality one shows
	// them being made (the owner's eyes, 2026-12-17: the Extras Drawer opened
	// four ways, epdtest.py --drawer).  Black and white stay in the quality one
	auto paint = [&](const unsigned char* pixels, long left, long top, long right, long bottom, RemarkableRefresh how, bool written = false)
	{
		const bool ask = how == kRefreshUI && gPanel->EachUpdatesWaveform();
		const int was = ask ? GraysIn(left, top, right, bottom) : 0;
		PaintRect(pixels, left, top, right, bottom);
		const int is = ask ? GraysIn(left, top, right, bottom) : 0;
		return was != 2 && is != 2 && (was == 1 || is == 1 || (ask && !written && gWindows.load() == 2)) ? kRefreshGray : how;
	};

	// the grays last sent: all of them, first, in the clean waveform
	gTurn = { 0, gWidth, gHeight, gScale };
	UpdateTurn(imageWidth, imageHeight, turnFlip);
	cleaner.SetSize(gWidth, gHeight);
	const size_t displayBytes = (size_t) (gWidth * gHeight);	// (the same turned either way)
	unsigned char* shown = (unsigned char*) malloc(displayBytes);
	memset(shown, 0, displayBytes);
	if (gPixels != nil)
		memcpy(shown, gPixels, displayBytes);
	PaintRect(shown, 0, 0, gWidth, gHeight);
	send(0, 0, imageWidth, imageHeight, kRefreshContent);
	// (eachUpdates: the display before its changes, to tell ink from its going)
	unsigned char* before = eachUpdates ? (unsigned char*) malloc(displayBytes) : nil;
	// and a change not ink is sent once the display has been still kQuietMs
	// (at most kHeldMs after it began): the Newton draws a view opening or
	// closing as three or four pictures over 100 to 150 ms, each over the
	// last, and the glass is still turning to one when the next comes -
	// seen as two steps, and ghosts (docs/host-remarkable.md, "Drawn once")
	const long kQuietMs = EnvLong("NEWTON_RM_QUIET", 40), kHeldMs = EnvLong("NEWTON_RM_HELD", 250);
	// (and during a tap: a button turns black under the pen, and the window
	// it opens, over it, would wait for the glass to have done that; with
	// the pen held down kTapMs, or moved, it is shown)
	const long kTapMs = EnvLong("NEWTON_RM_TAP", 250);
	auto penDownAt = started, penUpAt = started;
	bool holding = false;
	auto heldSince = started, drawnLast = started;
	bool tidyNow = false;		// a window opened while something was written: tidied without the pen's rest
	bool dragging = false;		// the pen is not writing but moving something: tidied at once, the pen still down
	bool tapped = false;		// the pen's last stroke was a tap
	long strokeL = 0, strokeT = 0, strokeR = 0, strokeB = 0;	// where the stroke under way has been
	// what went out quick, to go out again in the quality waveform
	long fingers = 0;						// how many touches are on the glass
	bool fingersRejected = false;			// a second finger came: none is the pen until all are off
	auto penLast = started - std::chrono::hours(1);	// the Marker's last event (the touch's hold-off)
	long inkL = 0, inkT = 0, inkR = 0, inkB = 0;		// what went out in the fast waveform since the last settle
	double changedScreens = 0;							// how much has changed since the last full refresh
	auto lastChange = std::chrono::steady_clock::now();
	auto lastLook = started - std::chrono::hours(1);	// when the display was last looked at for changes
	long touchId = -1;
	bool closed = false;

	signal(SIGTERM, TerminateSignal);
	signal(SIGINT, TerminateSignal);
	while (!gStopping.load() && !closed)
	{
		if (gTerminateAsked.load())
		{
			fprintf(stderr, "[host] reMarkable: asked to stop\n");
			closed = true;
			break;
		}
		const unsigned char* pixels = gPixels;
		long l, t, r, b;
		int wave = gWaveform.load();
		if (wave != waveformShown)
		{
			// the ink's waveform chosen on the Host panel
			waveformShown = wave;
			writing = false;
			inkR = inkL;
			policy = wave == 2 ? kWaveUI : kWaveFast;
			gPanel->SetPenInk(wave == 1);
			fprintf(stderr, "[host] reMarkable: the ink in the %s waveform\n", wave == 2 ? "gray" : wave == 1 ? "pen" : wave == 3 ? "pen, then fast" : wave == 4 ? "pen, then gray" : "fast");
		}
		int direct = gDirectPenAsked.exchange(-1);
		if (direct >= 0)
			gPanel->SetDirectPen(direct != 0);
		if (gClearAsked.exchange(false))
		{
			send(0, 0, imageWidth, imageHeight, kRefreshContent);		// (the ghosts cleared, as AppLoad's five-finger tap does)
			changedScreens = 0;
			cleaner.Cleaned();
		}
		if (UpdateTurn(imageWidth, imageHeight, turnFlip))
		{
			// the display turned, or the device: all of it again, in the
			// clean waveform
			if (gPenDown.load())
			{
				HostWindowPenUp();
				gPenDown.store(false);
			}
			touchId = -1;
			ovPending = false;
			ovR = ovL;
			inkR = inkL;
			if (pixels != nil)
				memcpy(shown, pixels, displayBytes);
			PaintRect(shown, 0, 0, gWidth, gHeight);
			send(0, 0, imageWidth, imageHeight, kRefreshContent);
			changedScreens = 0;
			cleaner.SetSize(gWidth, gHeight);
		}
		if (eachUpdates && writing && (dragging || !gPenDown.load()) && (dragging || tidyNow || std::chrono::steady_clock::now() >= restAt) && pixels != nil)
		{
			// the writing over: the window's own line and the Newton's ink
			// have only been added to since it began; now all of it as the
			// Newton has it - the ink tidied, recognised or gone - in one
			// update, the glass long done with the pen's
			const bool window = tidyNow;
			writing = tidyNow = dragging = false;
			if (ovR > ovL)
				Union(&inkL, &inkT, &inkR, &inkB, ovL, ovT, ovR, ovB);
			ovPending = false;
			ovR = ovL;
			if (inkL < 0) inkL = 0;
			if (inkT < 0) inkT = 0;
			if (inkR > gWidth) inkR = gWidth;
			if (inkB > gHeight) inkB = gHeight;
			if (inkR > inkL && inkB > inkT)
			{
				for (long y = inkT; y < inkB; y++)
					memcpy(shown + y * gWidth + inkL, pixels + y * gWidth + inkL, (size_t) (inkR - inkL));
				const RemarkableRefresh tidy = paint(shown, inkL, inkT, inkR, inkB, gWindows.load() == 1 ? kRefreshContent : kRefreshUI, !window);
				sendDisplay(inkL, inkT, inkR, inkB, tidy);
				if (trace.fOn)
					fprintf(stderr, "[rm] the writing tidied: %ld,%ld %ldx%ld, %.0f ms after the pen lifted\n", inkL, inkT, inkR - inkL, inkB - inkT,
							Ms(std::chrono::steady_clock::now() - penUpAt));
			}
			inkR = inkL;
		}
		if (ovPending && !(eachUpdates && writing) && !gPenDown.load() && std::chrono::steady_clock::now() >= ovRestoreAt && pixels != nil)
		{
			// the overlay taken back: what the Newton's display holds there now
			if (ovL < 0) ovL = 0;
			if (ovT < 0) ovT = 0;
			if (ovR > gWidth) ovR = gWidth;
			if (ovB > gHeight) ovB = gHeight;
			if (ovR > ovL && ovB > ovT)
			{
				for (long y = ovT; y < ovB; y++)
					memcpy(shown + y * gWidth + ovL, pixels + y * gWidth + ovL, (size_t) (ovR - ovL));
				PaintRect(pixels, ovL, ovT, ovR, ovB);
				sendDisplay(ovL, ovT, ovR, ovB, policy == kWaveUI || eachUpdates ? kRefreshUI : kRefreshInk);
				cleaner.Changed(ovL, ovT, ovR, ovB, nowMs());
				if (writing)
					Union(&inkL, &inkT, &inkR, &inkB, ovL, ovT, ovR, ovB);
			}
			ovPending = false;
			ovR = ovL;
		}
		if (!eachUpdates && writing && !gPenDown.load() && !ovPending && std::chrono::steady_clock::now() >= restAt)
		{
			// the writing over: the waveform for everything else again, and
			// what went out in the pen's sent once more in it
			writing = false;
			gPanel->SetPenInk(false);
			if (inkR > inkL)
				sendDisplay(inkL, inkT, inkR, inkB, waveformShown == 4 ? kRefreshUI : kRefreshInk);
			inkR = inkL;
		}
		if (trace.fOn && std::chrono::steady_clock::now() - lastReport > std::chrono::seconds(60))
		{
			counts.Report(Ms(std::chrono::steady_clock::now() - started) / 1000.0);
			lastReport = std::chrono::steady_clock::now();
		}
		// the pen's line: the Newton's live ink itself, drawn ahead of it -
		// its samples as they are taken, rounded to the pixel as the inker
		// rounds them, joined by the inker's own line (InkerLineSpans) with
		// its pen, so the ink then finds every pixel already there and adds
		// nothing (PaintInk: nothing sent).  Drawn from the pen's events
		// instead, four or five to a sample and one pixel wide, the line
		// went round a quick curve where the ink cut across, and the ink's
		// update came over the line's still under way: a line, a gap, a
		// line, until the writing was tidied (2026-12-20).  At most a
		// sample's interval (12.5 ms) behind the pen; a lift no sample saw
		// is no break in the ink and none in the line; nothing while the
		// Newton inks nothing (its pen size 0: the stroke world has had the
		// inker stop, InkerOff).  What a pass draws goes to the glass as one
		// update
		if (overlay)
		{
			long sx8, sy8;
			int starts;
			while (HostWindowNextPenSample(&sx8, &sy8, &starts))
			{
				const long h = (sx8 + 4) >> 3, v = (sy8 + 4) >> 3;	// (DrawInk's (x + 0x8000) >> 16)
				if (starts)
					linePoints.clear();
				if (!linePoints.empty() && linePoints.back().first == h && linePoints.back().second == v)
					continue;				// (a repeat is not inked again)
				if (linePoints.size() >= 512)
					linePoints.erase(linePoints.begin() + 1, linePoints.end() - 1);	// (a stroke not drawn yet, long held still: its ends kept)
				linePoints.emplace_back(h, v);
			}
			const long pen = HostWindowInkPen();
			if (lineWanted && !gLocked.load() && pen > 0 && linePoints.size() > 1)
			{
				struct Dots { uint16_t* image; long rowWords; };
				Dots dots = { gPanel->Pixels(), gPanel->RowWords() };
				long dl = 0, dt = 0, dr = 0, db = 0;	// (display pixels)
				for (size_t i = 1; i < linePoints.size(); i++)
				{
					long d[4];
					if (!HostWindowInkSpans(linePoints[i - 1].first, linePoints[i - 1].second, linePoints[i].first, linePoints[i].second,
											pen, gWidth, gHeight, d,
											[](long y, long a, long b, void* context)
											{
												Dots* dots = (Dots*) context;
												for (long x = a; x < b; x++)
												{
													long X, Y;
													gTurn.Pixel(x, y, &X, &Y);
													for (long j = 0; j < gScale; j++)
														for (long k = 0; k < gScale; k++)
															dots->image[(Y + j) * dots->rowWords + X + k] = 0;	// (black)
												}
											}, &dots))
						continue;
					Union(&dl, &dt, &dr, &db, d[0], d[1], d[2], d[3]);
				}
				if (dr > dl)
				{
					long L, T, R, B;
					gTurn.Rect(dl, dt, dr, db, &L, &T, &R, &B);
					send(L, T, R, B, policy == kWaveUI ? kRefreshUI : kRefreshInk);
					counts.fOverlay++;
					Union(&ovL, &ovT, &ovR, &ovB, dl, dt, dr, db);
					Union(&strokeL, &strokeT, &strokeR, &strokeB, dl, dt, dr, db);
				}
				linePoints.erase(linePoints.begin(), linePoints.end() - 1);
				if (!gPenDown.load() && ovR > ovL)
				{
					// (a stroke's last samples, after the pen lifted: undone
					// with the rest)
					ovPending = true;
					ovRestoreAt = std::chrono::steady_clock::now() + std::chrono::milliseconds(overlayHoldMs);
				}
			}
		}
		while (gSnapshotsAsked.load() > 0 && pixels != nil)
		{
			gSnapshotsAsked.fetch_sub(1);
			WriteSnapshot(pixels);
		}
		// (looked for only once the Newton has drawn, and with the pen up
		// at most once a frame - a change sooner left for the frame's end)
		long paceLeft = 0;
		bool dirty = gScreenDirty.exchange(false) || gWakePipe[0] < 0;
		auto lookNow = std::chrono::steady_clock::now();
		const bool tapping = eachUpdates && !gTapShown.load() && gPenDown.load() && !penDrawing && Ms(lookNow - penDownAt) < kTapMs;
		if (tapping && (dirty || holding))
		{
			holding = true;
			heldSince = drawnLast = lookNow;
			dirty = false;
			paceLeft = kTapMs - (long) Ms(lookNow - penDownAt) + 1;
		}
		else if (eachUpdates && !gPenDown.load() && (dirty || holding))
		{
			if (!holding)
				heldSince = lookNow;
			if (dirty)
				drawnLast = lookNow;
			long quietLeft = (gAnimations.load() ? 0 : kQuietMs) - (long) Ms(lookNow - drawnLast), heldLeft = kHeldMs - (long) Ms(lookNow - heldSince);
			paceLeft = quietLeft < heldLeft ? quietLeft : heldLeft;
			holding = paceLeft > 0;
			dirty = !holding;
			if (paceLeft < 0)
				paceLeft = 0;
		}
		else if (dirty && !gPenDown.load() && lookNow - lastLook < std::chrono::milliseconds(frameMs))
		{
			gScreenDirty.store(true);
			dirty = false;
			paceLeft = frameMs - (long) Ms(lookNow - lastLook);
			if (paceLeft < 1)
				paceLeft = 1;
		}
		if (gPenDown.load() && holding && !tapping)
		{
			holding = false;				// (the pen is at work: what was held goes out at once)
			dirty = true;
		}
		if (dirty)
			lastLook = lookNow;
		if (before != nil && dirty && writing)
			memcpy(before, shown, displayBytes);
		ChangedRect changed[kChangedRectsSent];
		long changes = dirty && pixels != nil ? FindChangedRects(pixels, shown, gWidth, gHeight, changed, kChangedRectsSent) : 0;
		if (changes > 0)
		{
			// each rectangle that changed painted (from shown, which now
			// holds it) and sent on its own: two changes far apart are not
			// sent as everything between them (ChangedRects.h)
			RemarkableRefresh how = waveformShown == 4 && !writing ? kRefreshUI
								  : policy == kWaveFast ? kRefreshInk : policy == kWaveUI ? kRefreshUI
								  : gPenDown.load() ? kRefreshInk : kRefreshUI;
			ChangedRect bounding = changed[0];
			long sent = 0;
			if (eachUpdates && how == kRefreshUI && !gPenDown.load())
			{
				// a window's worth of change goes out as one: all of it
				// seen to change together.  But not with grays between that
				// have not changed - the button bar, when a button's change
				// goes with its window's: grays flicker when they are sent
				long area = 0;
				for (long i = 0; i < changes; i++)
					area += changed[i].Area();
				if (area * 5 >= gWidth * gHeight)
				{
					changes = JoinChangedRects(changed, changes, shown, gWidth);
					if (gWindows.load() == 1)
						how = kRefreshContent;
				}
				for (long i = 0; i < changes; i++)
					bounding = ChangedUnion(bounding, changed[i]);
			}
			for (long i = 0; i < changes; i++)
			{
				l = changed[i].left;
				t = changed[i].top;
				r = changed[i].right;
				b = changed[i].bottom;
				RemarkableRefresh each = how;
				if (before != nil && how == kRefreshInk)
				{
					if (!gPenDown.load() && !(l < inkR + 8 && r > inkL - 8 && t < inkB + 8 && b > inkT - 8)
					 && !(ovR > ovL && l < ovR + 8 && r > ovL - 8 && t < ovB + 8 && b > ovT - 8))
					{
						// (away from the writing: a button, the clock)
						each = paint(shown, l, t, r, b, kRefreshUI);
						sendDisplay(l, t, r, b, each);
						trace.Updated(kHow[each], l, t, r, b);
						continue;
					}
					// (ink only adds: a pixel gone lighter, and it is the
					// writing recognised or rubbed out, which the pen's
					// waveform would leave a ghost of)
					long lighter = 0, darker = 0, underPen = 0;
					for (long y = t; y < b; y++)
						for (long x = l; x < r; x++)
						{
							const bool gone = shown[y * gWidth + x] < before[y * gWidth + x];
							lighter += gone;
							underPen += gone && x >= strokeL - 16 && x < strokeR + 16 && y >= strokeT - 16 && y < strokeB + 16;
							darker += shown[y * gWidth + x] > before[y * gWidth + x];
						}
					// only added to while something is being written: what
					// takes ink away waits for the pen to rest
					Union(&inkL, &inkT, &inkR, &inkB, l, t, r, b);
					// (more than a word or two, or something soon after a
					// tap: a window)
					long area = (r - l) * (b - t);
					if (!gPenDown.load() && (area * 8 >= gWidth * gHeight
							|| (tapped && area > 2500 && Ms(std::chrono::steady_clock::now() - penUpAt) < 400)))
						tidyNow = true;
					// (ink is not taken away under the stroke that makes it,
					// but for the caret: something dragged is.  Counted close to where
					// the stroke has been (a slider's knob is 32 high, and the
					// stroke that drags it a line): the word before may be recognised, its
					// ink gone, in the same rectangle as the stroke, and tidied
					// then the next word's ink waits for the glass)
					if (gPenDown.load() && underPen > 150)
						dragging = true;
					if (lighter > 0)
					{
						trace.Updated("held", l, t, r, b);
						continue;
					}
					long dl, dt, dr, db;
					if (!PaintInk(shown, l, t, r, b, &dl, &dt, &dr, &db))
					{
						counts.fInkOnGlass++;
						trace.Updated("on the glass", l, t, r, b);
						continue;
					}
					l = dl; t = dt; r = dr; b = db;
				}
				else
					each = paint(shown, l, t, r, b, how);
				sendDisplay(l, t, r, b, each);
				trace.Updated(kHow[each], l, t, r, b);
				if (trace.fOn && eachUpdates && !gPenDown.load())
					fprintf(stderr, "[rm]   %.0f ms after the pen lifted, %.0f ms after the Newton last drew\n",
							Ms(std::chrono::steady_clock::now() - penUpAt), Ms(std::chrono::steady_clock::now() - drawnLast));
				if (waveformShown >= 3 ? writing : how == kRefreshInk)
					Union(&inkL, &inkT, &inkR, &inkB, l, t, r, b);
				bounding = ChangedUnion(bounding, changed[i]);
				sent += changed[i].Area();
				cleaner.Changed(l, t, r, b, nowMs());
			}
			counts.Changed(changes, sent, bounding.Area());
			changedScreens += (double) sent / (double) (gWidth * gHeight);
			lastChange = std::chrono::steady_clock::now();
		}
		else if (!gPenDown.load()
			  && std::chrono::steady_clock::now() - lastChange > std::chrono::milliseconds(settleMs))
		{
			// the screen is still: its grays back where the pen went fast,
			// and now and then the ghosts cleared
			if (fullScreens > 0 && changedScreens >= (double) fullScreens)
			{
				send(0, 0, imageWidth, imageHeight, kRefreshContent);
				changedScreens = 0;
				cleaner.Cleaned();
				inkR = inkL;
			}
			else if (inkR > inkL && policy == kWaveSwitch)
			{
				sendDisplay(inkL, inkT, inkR, inkB, kRefreshUI);
				inkR = inkL;
			}
		}

		// the pen's waveform leaves ghosts of everything: cleared by a full
		// refresh once nobody is drawing (GhostCleaner.h)
		long cleanWait = -1;
		if (waveformShown == 1 && !gPenDown.load() && !ovPending)
		{
			cleanWait = cleaner.Wait(gCleanAfter.load(), nowMs());
			if (cleanWait == 0 && paceLeft == 0)
			{
				send(0, 0, imageWidth, imageHeight, kRefreshContent);
				counts.fCleaned++;
				if (trace.fOn)
					fprintf(stderr, "[rm] the ghosts cleared at %lld ms\n", nowMs());
				changedScreens = 0;
				cleaner.Cleaned();
				cleanWait = -1;
			}
		}

		// the pen, the keys: one event, then whatever else is waiting
		// (the wait is the refresh's pace, thirty times a second)
		RemarkableEvent event;
		// (the pen down: the ink's pace; a change waiting for the frame's
		// end; the overlay to undo or the screen to settle: a frame; else
		// nothing until the Newton draws, the pen, AppLoad or a setting)
		long wait;
		if (gPenDown.load())
			wait = inkFrameMs;
		else if (paceLeft > 0)
			wait = paceLeft;
		else if (ovPending || writing || gWakePipe[0] < 0
			  || std::chrono::steady_clock::now() - lastChange <= std::chrono::milliseconds(settleMs + frameMs))
			wait = frameMs;
		else
			wait = kIdleWaitMs;
		if (cleanWait > 0 && cleanWait < wait)
			wait = cleanWait;
		while (gPanel->Poll(&event, wait))
		{
			wait = 0;
			// the pen to an eighth of a display pixel: at 2x the panel has
			// twice the display's pixels and the Marker several readings to
			// each, which a whole display pixel would throw away (the
			// MessagePad's resistive tablet read about eight to the pixel);
			// NEWTON_RM_PEN_WHOLE=1 gives the Newton whole pixels only.  The
			// point is the image's, turned back to the display's (PanelTurn.h)
			long x8, y8;
			gTurn.Point8(event.x - originX, event.y - originY, &x8, &y8);
			long x = x8 >= 0 ? x8 / 8 : -1, y = y8 >= 0 ? y8 / 8 : -1;
			if (wholePixels) { x8 = x * 8; y8 = y * 8; }
			if (x8 < 0) x8 = 0;
			if (y8 < 0) y8 = 0;
			if (x8 > gWidth * 8 - 1) x8 = gWidth * 8 - 1;
			if (y8 > gHeight * 8 - 1) y8 = gHeight * 8 - 1;
			if (x < 0) x = 0;
			if (y < 0) y = 0;
			if (x >= gWidth) x = gWidth - 1;
			if (y >= gHeight) y = gHeight - 1;
			if (event.kind == RemarkableEvent::kPenDown || event.kind == RemarkableEvent::kPenMove
			 || event.kind == RemarkableEvent::kPenUp)
			{
				penLast = std::chrono::steady_clock::now();
				if (touchId >= 0)
				{
					// the Marker came while a finger was the pen: the Marker it is
					touchId = -1;
					fingersRejected = true;
					if (gPenDown.load())
					{
						HostWindowPenUp();
						gPenDown.store(false);
					}
				}
			}
			else if (event.kind == RemarkableEvent::kTouchDown)
			{
				fingers++;
				// (AppLoad's count put right by the device's: a release it
				// never sent would otherwise keep every finger from being
				// the pen for the rest of the session - PalmGuard.h)
				long onGlass = gPanel->TouchContacts();
				if (onGlass >= 0 && onGlass < fingers)
				{
					if (trace.fOn)
						fprintf(stderr, "[rm] touches: %ld counted, %ld on the glass\n", fingers, onGlass);
					fingers = onGlass > 1 ? onGlass : 1;		// (at least this one: a quick tap may be up already)
					if (fingers == 1)
					{
						fingersRejected = false;
						if (touchId >= 0 && event.id != touchId && !gPenDown.load())
							touchId = -1;			// (a finger whose release was lost, no longer the pen)
					}
				}
				bool markerNear = std::chrono::steady_clock::now() - penLast < std::chrono::milliseconds(touchHoldoffMs);
				if (touchId >= 0 && event.id != touchId)
				{
					// a second finger: the first one's stroke ended where it was
					touchId = -1;
					fingersRejected = true;
					event.kind = RemarkableEvent::kPenUp;
				}
				else if (gTouchIsPen.load() && touchId < 0 && fingers == 1 && !fingersRejected && !gPenDown.load() && !markerNear)
				{
					// (and not while the Marker hovers or a palm rests on
					// the glass, which the devices say: PalmGuard.h)
					const char* refused = gPanel->TouchRefused(touchHoldoffMs);
					if (refused == nil)
					{
						touchId = event.id;
						event.kind = RemarkableEvent::kPenDown;
						counts.fTouchPen++;
					}
					else
					{
						fingersRejected = true;		// (not the pen until every finger is off the glass)
						counts.fTouchRefusedGuard++;
						if (trace.fOn)
							fprintf(stderr, "[rm] touch refused: %s\n", refused);
					}
				}
				else if (gTouchIsPen.load() && touchId < 0)
				{
					counts.fTouchRefusedWindow++;
					if (trace.fOn)
						fprintf(stderr, "[rm] touch not the pen: %ld fingers%s%s%s\n", fingers,
								fingersRejected ? ", a second finger came" : "", gPenDown.load() ? ", the pen down" : "",
								markerNear ? ", the Marker just up" : "");
				}
			}
			else if (event.kind == RemarkableEvent::kTouchMove)
			{
				if (touchId >= 0 && event.id == touchId)
					event.kind = RemarkableEvent::kPenMove;
			}
			else if (event.kind == RemarkableEvent::kTouchUp)
			{
				if (fingers > 0)
					fingers--;
				long onGlass = gPanel->TouchContacts();
				if (onGlass >= 0 && onGlass < fingers)
					fingers = onGlass;
				if (fingers == 0)
					fingersRejected = false;
				if (touchId >= 0 && event.id == touchId)
				{
					touchId = -1;
					event.kind = RemarkableEvent::kPenUp;
				}
			}
			switch (event.kind)
			{
			case RemarkableEvent::kPenDown:
				if (!gPenDown.load())
				{
					gPenDown.store(true);
					penDownAt = std::chrono::steady_clock::now();
					cleaner.Pen(nowMs());
					trace.PenEvent(true);
					HostWindowPenDownFine(x8, y8);
					penLogging = penLog != nil && !HostPasswordFormOpen();
					if (penLogging)
						fprintf(penLog, "%.0f 0 %.3f %.3f\n", Ms(std::chrono::steady_clock::now() - started), x8 / 8.0, y8 / 8.0);
					OverlayPoint(x8, y8, &penX, &penY);
					penDownX = penX;
					penDownY = penY;
					penDrawing = false;
					lineWanted = false;
					strokeR = strokeL;
					counts.fStrokes++;
				}
				break;
			case RemarkableEvent::kPenMove:
				if (gPenDown.load())
				{
					trace.PenEvent(false);
					HostWindowPenMoveFine(x8, y8);
					if (penLogging)
						fprintf(penLog, "%.0f 1 %.3f %.3f\n", Ms(std::chrono::steady_clock::now() - started), x8 / 8.0, y8 / 8.0);
					if (overlay)
					{
						long px, py;
						OverlayPoint(x8, y8, &px, &py);
						// not for a tap: only once the pen has moved two display pixels
						if (!penDrawing && (labs(px - penDownX) >= 2 * gScale || labs(py - penDownY) >= 2 * gScale))
						{
							penDrawing = true;
							if (waveformShown >= 3 && !writing)
							{
								writing = true;			// (a tap is not: what it opens is drawn cleanly)
								inkR = inkL;
								gPanel->SetPenInk(true);
							}
						}
						if (penDrawing && gLocked.load())
						{
							// (the lock screen has nothing to write on: no line,
							// but where the stroke has been is still wanted, to
							// tell that its slider is being dragged)
							long dl, dt, dr, db;
							gTurn.DisplayRect(std::max(0L, std::min(penX, px)), std::max(0L, std::min(penY, py)),
											  std::min(imageWidth, std::max(penX, px) + 1), std::min(imageHeight, std::max(penY, py) + 1), &dl, &dt, &dr, &db);
							Union(&strokeL, &strokeT, &strokeR, &strokeB, dl, dt, dr, db);
							penX = px;
							penY = py;
						}
						else if (penDrawing)
						{
							lineWanted = true;			// (drawn from the samples)
							penX = px;
							penY = py;
						}
					}
				}
				break;
			case RemarkableEvent::kPenUp:
				if (gPenDown.load())
				{
					HostWindowPenUp();
					if (penLogging)
					{
						fprintf(penLog, "%.0f 2 %.3f %.3f\n", Ms(std::chrono::steady_clock::now() - started), x8 / 8.0, y8 / 8.0);
						fflush(penLog);
					}
					gPenDown.store(false);
					penUpAt = std::chrono::steady_clock::now();
					tapped = !penDrawing;
					cleaner.Pen(nowMs());
					trace.PenUp();
					restAt = std::chrono::steady_clock::now() + std::chrono::milliseconds(eachUpdates ? gInkRest.load() : restMs);
					if (penDrawing && ovR > ovL)
					{
						ovPending = true;
						ovRestoreAt = std::chrono::steady_clock::now() + std::chrono::milliseconds(overlayHoldMs);
					}
					penDrawing = false;
				}
				break;
			case RemarkableEvent::kKeyDown:
			case RemarkableEvent::kKeyUp:
				if (event.key >= 0)
					HostWindowKey(event.key, event.kind == RemarkableEvent::kKeyDown);
				break;
			case RemarkableEvent::kRotated:
				// the tablet turned (or the folio folded back): the Newton's
				// screen turned to match, and the picture with it
				gRotation.store(event.x);
				HostWindowDeviceRotation(event.x);
				break;
			case RemarkableEvent::kClosed:
				closed = true;
				break;
			default:
				break;
			}
		}
	}
	if (trace.fOn)
		counts.Report(Ms(std::chrono::steady_clock::now() - started) / 1000.0);
	if (penLog != nil)
		fclose(penLog);
	free(shown);
	free(before);
	gPanel->Finish();
	if (closed)
		HostWindowClosed();				// AppLoad closed it: the run ends, as a window's close button ends it
}


bool
HostWindowStart(long width, long height, const unsigned char* pixels, const char* title, long scale)
{
	(void) title;
	// the panel: AppLoad's qtfb, when AppLoad started newton (QTFB_KEY), or
	// newton's own with NEWTON_RM_PANEL_DRIVER=epaper (EpaperPanel.cpp)
	long panelWidth = 0, panelHeight = 0;
	const char* driver = getenv("NEWTON_RM_PANEL_DRIVER");
	gPanel = driver != nil && strcmp(driver, "epaper") == 0 ? NewEpaperPanel() : NewQTFBPanel();
	if (!gPanel->NativeSize(&panelWidth, &panelHeight))
	{
		delete gPanel;
		gPanel = nil;
	}
	if (gPanel == nil)
		return false;					// no panel here: the world runs headless
	gWidth = width;
	gHeight = height;
	gPixels = pixels;
	gScale = scale;
	if (width > height && panelWidth < panelHeight)
	{
		// a landscape display (HostWindowPreferredDisplay): AppLoad shows it
		// on the panel turned, so it has the panel's sides the other way
		long t = panelWidth;
		panelWidth = panelHeight;
		panelHeight = t;
	}
	if (gScale <= 1)
	{
		gScale = 1;
		while (width * (gScale + 1) <= panelWidth && height * (gScale + 1) <= panelHeight)
			gScale++;
	}
	if (width * gScale > panelWidth || height * gScale > panelHeight)
		fprintf(stderr, "[host] reMarkable: %ld x %ld at %ld x is more than the panel's %ld x %ld\n",
				width, height, gScale, panelWidth, panelHeight);
	if (gWakePipe[0] < 0 && pipe2(gWakePipe, O_NONBLOCK | O_CLOEXEC) != 0)
		gWakePipe[0] = gWakePipe[1] = -1;	// (none: the window looks every frame, as before)
	gPanel->SetWakeFd(gWakePipe[0]);
	gScreenDirty.store(true);
	signal(SIGUSR2, SnapshotSignal);
	gStopping.store(false);
	gStarted.store(false);
	gFailed.store(false);
	gThread = new std::thread(WindowThread);
	while (!gStarted.load())
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	if (gFailed.load())
	{
		gThread->join();
		delete gThread;
		gThread = nil;
		return false;
	}
	if (gPanel->EachUpdatesWaveform())
		gSleeps = SlumberStart();		// (nobody else keeps the tablet awake now)
	return true;
}


// The display's shape, chosen once as newton starts, since the
// framebuffer's size is fixed when it is asked for: NEWTON_RM_ORIENTATION=
// portrait (the default: --display as it is), landscape, auto (landscape
// while the type folio is attached), or appload (a newer AppLoad with
// supportsRotation in the manifest turns it as the tablet turns).  AppLoad
// v0.4.2 (the owner's, on software 3.25) keeps its full-screen window
// portrait when the interface turns to landscape with the folio and scales
// it to the screen's height, so a landscape picture only comes out smaller
// there - and the scaling slowed AppLoad enough to hold up newton's updates
// and bunch the pen's events (jagged ink).  docs/host-remarkable.md, "Rotation"
void
HostWindowPreferredDisplay(long* width, long* height)
{
	if (gStartScale >= 1 && gStartScale <= 4)
	{
		// the Host panel's Screen size: the panel over the scale, portrait,
		// whatever --display said
		long panelWidth, panelHeight;
		RemarkablePanelSize(&panelWidth, &panelHeight);
		*width = (panelWidth / gStartScale) & ~1L;
		*height = (panelHeight / gStartScale) & ~1L;
	}
	const char* how = getenv("NEWTON_RM_ORIENTATION");
	if (how != nil && strcmp(how, "appload") == 0)
		return;
	bool landscape;
	if (how != nil && strcmp(how, "auto") == 0)
		landscape = RemarkableFolioAttached();
	else
		landscape = how != nil && strcmp(how, "landscape") == 0;
	if (landscape != (*width > *height))
	{
		long t = *width;
		*width = *height;
		*height = t;
	}
	fprintf(stderr, "[host] reMarkable: the display %ld x %ld (%s%s)\n", *width, *height,
			landscape ? "landscape" : "portrait", how != nil && strcmp(how, "auto") == 0 ? (landscape ? ": the folio is attached" : ": no folio") : "");
}


bool
HostWindowOption(const char* name, long* value)
{
	// (the panel's size is the device's, known before the window opens -
	// the Host settings read the screen size kept for this start then)
	long panelWidth, panelHeight;
	RemarkablePanelSize(&panelWidth, &panelHeight);
	if (strcmp(name, "panelWidth") == 0)
		{ *value = panelWidth; return true; }
	if (strcmp(name, "panelHeight") == 0)
		{ *value = panelHeight; return true; }
	// the rest only with a panel open (headless: none of them applies), and
	// only what that panel can do
	if (gPanel == nil)
		return false;
	// (a panel of newton's own: its settings are listed, and kept, when it is
	// offered but not in use - the page shows them dimmed)
	const bool fast = gPanel->EachUpdatesWaveform(), offered = fast || getenv("NEWTON_RM_DIRECT") != nil;
	if (strcmp(name, "touch") == 0)
		{ *value = gTouchIsPen.load() ? 1 : 0; return true; }
	if (strcmp(name, "waveform") == 0 && gPanel->HasPenInk())
		{ *value = gWaveform.load() < 0 ? 0 : gWaveform.load(); return true; }
	if (strcmp(name, "directPen") == 0 && gPanel->HasDirectPen())
	{
		int asked = gDirectPenAsked.load();
		*value = asked >= 0 ? asked : (gPanel != nil && gPanel->DirectPen() ? 1 : 0);
		return true;
	}
	if (strcmp(name, "windows") == 0 && offered)
		{ *value = gWindows.load(); return true; }
	// (offered by a run.sh that can start newton either way: package.py --direct)
	if (strcmp(name, "directScreen") == 0 && getenv("NEWTON_RM_DIRECT") != nil)
		{ *value = gPanel->EachUpdatesWaveform() ? 1 : 0; return true; }
	if (strcmp(name, "sleeps") == 0)
		{ *value = gSleeps ? 1 : 0; return true; }
	if (strcmp(name, "fastScreen") == 0)
		{ *value = fast ? 1 : 0; return true; }
	if (strcmp(name, "animations") == 0 && offered)
		{ *value = gAnimations.load() ? 1 : 0; return true; }
	if (strcmp(name, "tapShown") == 0 && offered)
		{ *value = gTapShown.load() ? 1 : 0; return true; }
	if (strcmp(name, "inkRest") == 0 && offered)
		{ *value = gInkRest.load(); return true; }
	if (strcmp(name, "penCleanAfter") == 0 && gPanel->HasPenInk())
		{ *value = gCleanAfter.load(); return true; }
	if (strcmp(name, "clearGhosts") == 0)
		{ *value = 0; return true; }
	if (strcmp(name, "scale") == 0)
		{ *value = gScale; return true; }
	return false;
}


bool
HostWindowSetOption(const char* name, long value)
{
	if (strcmp(name, "touch") == 0)
		gTouchIsPen.store(value != 0);
	else if (strcmp(name, "waveform") == 0)
		{ if (value < 0 || value > 4 || (gPanel != nil && gPanel->EachUpdatesWaveform())) return false; gWaveform.store((int) value); }
	else if (strcmp(name, "windows") == 0)
		{ if (value < 0 || value > 2) return false; gWindows.store((int) value); }
	else if (strcmp(name, "locked") == 0)
		gLocked.store(value != 0);
	else if (strcmp(name, "animations") == 0)
		gAnimations.store(value != 0);
	else if (strcmp(name, "tapShown") == 0)
		gTapShown.store(value != 0);
	else if (strcmp(name, "inkRest") == 0)
		{ if (value < 0) return false; gInkRest.store(value); }
	else if (strcmp(name, "directPen") == 0)
		gDirectPenAsked.store(value != 0 ? 1 : 0);
	else if (strcmp(name, "penCleanAfter") == 0)
		{ if (value < 0) return false; gCleanAfter.store(value); }
	else if (strcmp(name, "clearGhosts") == 0)
		{ if (value != 0) gClearAsked.store(true); }
	else if (strcmp(name, "startScale") == 0)
		gStartScale = value;					// (before the window starts: HostWindowPreferredDisplay)
	else
		return false;
	WakeWindow();
	return true;
}


// (the shims called as the event loop would call them)
void
HostWindowPostPen(long x, long y, int what)
{
	if (what == 0)
	{
		gPenDown.store(true);
		HostWindowPenDown(x, y);
	}
	else if (what == 1)
		HostWindowPenMove(x, y);
	else
	{
		gPenDown.store(false);
		HostWindowPenUp();
	}
}


// a panel has no position to keep across a restart
bool
HostWindowPosition(long* x, long* y)
{
	(void) x;
	(void) y;
	return false;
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
	WakeWindow();
	if (gThread != nil)
	{
		gThread->join();
		delete gThread;
		gThread = nil;
	}
	if (gPanel != nil)
	{
		gPanel->Close();
		delete gPanel;
		gPanel = nil;
	}
}


// the window runs on a thread of its own: the machine is simply run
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
