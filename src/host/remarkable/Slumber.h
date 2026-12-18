/*
	File:		host/remarkable/Slumber.h

	Contains:	The tablet's own sleep, under a newton that has it to itself
				(EpaperPanel.cpp: xochitl stopped).  Host code (no ROM
				counterpart); docs/host-remarkable.md, "Sleep".

				The tablet suspends by itself whenever nobody holds a wake
				lock (/sys/power/autosleep is "mem"); on its charger udev
				holds one, else xochitl does.  With xochitl gone newton must,
				or the tablet goes to sleep under the pen.  So newton holds
				one, "newton", but for the time the Newton itself is off
				(PlatformPowerOffSystem, through hal/host/Host.h's
				gHostSleepWait): the pen, the power button or the Newton's
				next alarm then resumes the tablet, and the lock is taken
				again before the Newton runs.

				(Slumber.cpp is newton's own, not the window library's,
				which has no Newton headers: HostWindow.h.)
*/

#ifndef __HOST_REMARKABLE_SLUMBER_H
#define __HOST_REMARKABLE_SLUMBER_H

// the lock taken and the Newton's sleep made the tablet's; ==> whether it can
// be (no wake lock to write: not a tablet, or not root).  NEWTON_RM_WAKE_DIR
// is another /sys/power, for a test
bool	SlumberStart(void);
bool	SlumberAsleep(void);			// the Newton is off now, the tablet suspended or about to be

#endif	/* __HOST_REMARKABLE_SLUMBER_H */
