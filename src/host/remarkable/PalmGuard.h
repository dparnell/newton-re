/*
	File:		host/remarkable/PalmGuard.h

	Contains:	Whether a touch on a reMarkable's glass may be the pen just
				now, or is most likely the writing hand (docs/host-remarkable.md,
				"Palm rejection").

				A finger is the pen (a tap or a drag, as on a MessagePad's
				resistive glass), but the hand holding the Marker rests on
				the glass too, and each time it lands it would be a tap -
				the caret jumps to where the palm came down.  The window
				already refuses a touch while the Marker is down or was
				within the hold-off, and a second finger; this adds what
				the devices themselves say, read alongside xochitl:

				- the Marker in range: its BTN_TOOL_PEN (or _RUBBER) is held
				  while it hovers above the glass, a centimetre or so, and
				  between words and lines the pen hovers while the hand
				  moves.  A touch is refused while the Marker is in range
				  and for the hold-off after it leaves.
				- a palm on the glass: the touch device ("Elan touch input",
				  multitouch protocol B) gives each contact's
				  ABS_MT_TOUCH_MAJOR and now and then ABS_MT_TOOL_TYPE
				  MT_TOOL_PALM (2).  A contact that is a palm - that tool,
				  or a major of at least `palmMajor` - refuses every touch
				  while it is on the glass and for the hold-off after it
				  lifts.

				Measured on a Paper Pro Move (2026-12-04, three minutes of
				writing with the hand resting, the Marker held above the
				glass, the palm put down before the pen, and one-finger
				taps; tools/host/rmtouch.py): every palm contact but one
				began with the Marker in range, and that one (the palm put
				down before the pen) reported 21 at once.  A palm's first
				major is often 16, reaching 21 to 33 tens of milliseconds
				later, so the Marker's range does most of the work; the
				finger taps reported 12 and 8 (one reached 16).  The
				window's old rule (the Marker's last contact 800 ms ago)
				took 8 palm contacts for the pen - two of them moved the
				caret, and the next words went there; this one took none,
				and all 14 taps.

				Plain sums, no headers: tests/test_PalmGuard.cpp.
*/

#ifndef __REMARKABLE_PALMGUARD_H
#define __REMARKABLE_PALMGUARD_H

struct PalmGuard
{
	enum { kSlots = 16, kToolPalm = 2 };				// (linux/input.h's MT_TOOL_PALM)
	enum Reason { kNotRefused = 0, kMarkerInRange, kMarkerJustLeft, kPalmOnGlass, kPalmJustLifted };

	long		fHoldoffMs = 800;		// after the Marker leaves range or a palm lifts
	long		fPalmMajor = 21;		// a contact this large is a palm (the Move's units)

	// the Marker
	bool		fMarkerNear = false;
	long long	fMarkerLeftAt = -1000000;
	// the touch device's contacts, by slot
	int			fSlot = 0;
	bool		fActive[kSlots] = {};
	bool		fPalm[kSlots] = {};
	long long	fPalmLiftedAt = -1000000;
	bool		fSeenTouchDevice = false;

	// BTN_TOOL_PEN / BTN_TOOL_RUBBER: the Marker came into range, or left it
	void		MarkerRange(bool near, long long ms)
	{
		if (fMarkerNear && !near)
			fMarkerLeftAt = ms;
		fMarkerNear = near;
	}

	// the touch device's ABS_MT_SLOT, ABS_MT_TRACKING_ID (-1: the contact
	// lifted), ABS_MT_TOUCH_MAJOR and ABS_MT_TOOL_TYPE, as they come
	void		Slot(int slot)
	{
		fSlot = slot >= 0 && slot < kSlots ? slot : -1;
	}
	void		TrackingId(int id, long long ms)
	{
		fSeenTouchDevice = true;
		if (fSlot < 0)
			return;
		if (id >= 0)
		{
			fActive[fSlot] = true;
			fPalm[fSlot] = false;
		}
		else
		{
			if (fActive[fSlot] && fPalm[fSlot])
				fPalmLiftedAt = ms;
			fActive[fSlot] = false;
			fPalm[fSlot] = false;
		}
	}
	void		Major(int major)
	{
		// (a palm lands edge first and grows: once large, a palm it stays)
		if (fSlot >= 0 && fActive[fSlot] && major >= fPalmMajor)
			fPalm[fSlot] = true;
	}
	void		ToolType(int tool)
	{
		if (fSlot >= 0 && fActive[fSlot] && tool == kToolPalm)
			fPalm[fSlot] = true;
	}

	// how many contacts are on the glass, as the touch device says (-1:
	// nothing has come from it yet).  The window counts AppLoad's touches
	// too, and AppLoad does not always send a release - seemingly not for
	// a contact cancelled while the Marker writes - so its count can stay
	// above zero for good and no finger is the pen again; this corrects it
	long		Contacts(void) const
	{
		if (!fSeenTouchDevice)
			return -1;
		long n = 0;
		for (int i = 0; i < kSlots; i++)
			n += fActive[i] ? 1 : 0;
		return n;
	}

	// whether a touch may be the pen at that moment: kNotRefused, or why not
	Reason		Refuses(long long ms) const
	{
		if (fMarkerNear)
			return kMarkerInRange;
		if (ms - fMarkerLeftAt < fHoldoffMs)
			return kMarkerJustLeft;
		for (int i = 0; i < kSlots; i++)
			if (fActive[i] && fPalm[i])
				return kPalmOnGlass;
		if (ms - fPalmLiftedAt < fHoldoffMs)
			return kPalmJustLifted;
		return kNotRefused;
	}

	static const char*	ReasonName(Reason reason)
	{
		switch (reason)
		{
		case kMarkerInRange:	return "the Marker in range";
		case kMarkerJustLeft:	return "the Marker just left";
		case kPalmOnGlass:		return "a palm on the glass";
		case kPalmJustLifted:	return "a palm just lifted";
		default:				return "not refused";
		}
	}
};

#endif	/* __REMARKABLE_PALMGUARD_H */
