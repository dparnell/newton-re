/*
	File:		hal/host/HostTablet.h

	Contains:	The host's tablet.  Two ways into the tablet buffer
				(recognition/TabletBuffer.h) that the inker reads:

				  - the panel: the host's tablet driver (HostTabletDriver.cpp),
				    a TTabletDriver registered as "TMainTabletDriver", samples
				    the pen on the window as the MP2x00's samples its ADC -
				    raw 12-bit readings, eight to the pixel, turned into the
				    screen's coordinates by the calibration (so Align Pen
				    works), put in from its interrupt every sampling interval
				    while the pen is down.  The window's mouse is this pen
				    (HostTabletRawPenDown/Move/Up), and so is a script's
				    HostTabletRawTap.  Out of the box the panel sits square
				    on the display and the factory calibration is exact; a
				    test can put it askew (HostTabletSetSkew, or
				    NEWTON_TABLET_SKEW="dx,dy,sx,sy") to see the calibration
				    correct it, and have the calibration screen's targets
				    tapped for it (HostTabletAutoCalibrate).
				  - the test pen: records in the screen's coordinates put in
				    straight away (HostTabletPenDown/Move/Up), or queued
				    (HostTabletQueue...) to be fed one at a time - a tick of
				    a Wait each when the OS is not running (HostTabletInit
				    installs the wait hook, os600/user/UserBoot.h
				    gHostWaitHook, which stands in for the inker there), an
				    idle of the inker each when it is and the pen is paced.
*/

#ifndef __HAL_HOST_TABLET_H
#define __HAL_HOST_TABLET_H

#ifndef __NEWTON_H
#include "Newton.h"
#endif

void	HostTabletInit(void);								// the tablet buffer emptied, the wait hook installed, the driver registered
void	HostTabletPenDown(long x, long y, ULong time);		// a pen-down record (time 0: now), then a sample at the point
void	HostTabletPenMove(long x, long y, ULong pressure = 3);	// a sample (pixels; the pressure 0-7)
void	HostTabletPenUp(ULong time);						// a pen-up record (time 0: now)
ULong	HostTabletSample(long x, long y, ULong pressure = 3);	// the sample word for a point
Boolean	HostTabletBypassed(void);							// the tablet bypassed (the journal playing): the window's pen is ignored

// the panel (HostTabletDriver.cpp)
class TTabletDriver;
void	HostTabletRegisterDriver(void);						// "TMainTabletDriver" registered for TabInitialize to find
TTabletDriver*	HostTabletMakeDriver(void);					// ... or one made (no OS)
void	HostTabletRawPenDown(long x, long y);				// the pen on the window (pixels; any thread)
void	HostTabletRawPenMove(long x, long y);
void	HostTabletRawPenDownFine(long x8, long y8);		// the same in eighths of a pixel: a window on a panel finer than the display (the reMarkable's, at 2x)
void	HostTabletRawPenMoveFine(long x8, long y8);
void	HostTabletRawPenUp(void);
// Where the Newton will put a point of the window (eighths of a pixel): the
// panel's reading of it turned by the pen calibration (Align Pen) as the
// driver turns each sample - for a host that draws the pen's line itself
// ahead of the Newton's ink (the reMarkable's pen overlay), so the two lie
// on each other.  The point unchanged when there is no driver yet or Align
// Pen is under way.
void	HostTabletCalibrated8(long x8, long y8, long* cx8, long* cy8);
// The points the Newton's samples put the pen at (eighths of a display
// pixel, the calibration applied), in the order they are taken - for a
// host that draws the pen's line itself ahead of the Newton's ink (the
// reMarkable's pen overlay): drawn as straight pieces from sample to
// sample, the line is the Newton's own, its corners cut where the ink's
// are, and a lift too short for a sample to see no break in it.  Kept only
// once asked for; `starts` marks a stroke's first point, and the first
// after any the host fell too far behind to be kept.  One reader.
void	HostTabletKeepSamples(void);
Boolean	HostTabletNextSample(long* x8, long* y8, Boolean* starts);
void	HostTabletRawTap(long x, long y, ULong milliseconds);	// down at (x, y) for so long, then up
// A scripted tap's press and release (HostTabletRawTap, and the calibration
// targets' taps) handed to this instead of put on the panel straight away,
// when it is set: newton --window-pen sets the window's (HostWindow.h's
// HostWindowPostPen), so that a test's taps come in as the mouse's do -
// through the window and its shims - and that path is tested too.
extern void	(*gHostTabletTapHook)(long x, long y, Boolean down);
void	HostTabletSetSkew(double dx, double dy, double sx, double sy);	// the panel reads the point (x*sx+dx, y*sy+dy)
void	HostTabletAutoCalibrate(Boolean on);				// the calibration screen's targets tapped as they appear
void	HostTabletCalibrationTarget(short h, short v);		// (Inker.h's gInkerCalibrationTargetHook)
Boolean	HostTabletCalibrationTargetAt(long* h, long* v);	// the last target shown; ==> whether there has been one
Boolean	HostTabletDriverBypassed(void);
long	HostTabletDriverState(void);						// a kTabletState..., or -1 with no driver
long	HostTabletShutDowns(void);							// how many times the driver has been shut down (the machine's sleeps)

// queued records, fed one per tick of a Wait (or by HostTabletPump)
void	HostTabletQueuePenDown(long x, long y, ULong time);
void	HostTabletQueuePenMove(long x, long y, ULong pressure = 3);
void	HostTabletQueuePenUp(ULong time);
void	HostTabletQueueNothing(void);						// a tick with no record
Boolean	HostTabletPump(void);								// the next queued record fed and the strokes read; ==> whether there was one
long	HostTabletQueued(void);								// records still queued
void	HostTabletSetPaced(Boolean paced);					// with the inker running: queued records fed an idle at a time rather than at once
void	HostTabletSettle(void);							// with the inker running: waited for until it and the stroke world have read everything (a script's IdleStrokes)
void	HostTabletWait(ULong ticks);						// the wait hook: ticks records pumped, then the strokes read

#endif	/* __HAL_HOST_TABLET_H */
