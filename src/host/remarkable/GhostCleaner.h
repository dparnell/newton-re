/*
	File:		host/remarkable/GhostCleaner.h

	Contains:	When the e-ink panel's ghosts are to be cleared by a full
				(flashing) refresh while the ink is in the pen's waveform
				(docs/host-remarkable.md, "The ghosts cleaned up").

				AppLoad's waveform is the whole window's, so with the pen's -
				the quickest, and the one that leaves the most behind -
				everything the Newton draws ghosts, not the ink alone.  A
				full refresh takes that away but flashes, so it waits until
				nobody is drawing: until the screen has been still for the
				time asked for, or, when a large part of it has changed since
				the pen was last down (an application opened, the keyboard
				put away, a page turned), for kGhostBigPause.  What has
				changed is kept as cells of a kGhostGrid by kGhostGrid grid,
				so that the same place changing again and again (the clock's
				minute) counts once, and is not worth a flash by itself.

				Plain integer sums, the time given by the caller; no Newton or
				platform headers (the window library is built without them);
				tested by tests/test_GhostCleaner.cpp.
*/

#ifndef __GHOSTCLEANER_H
#define __GHOSTCLEANER_H

#include <string.h>

enum
{
	kGhostGrid = 32,			// cells across the screen, and down it
	kGhostWorthIt = 10,			// cells changed (1% of them) before a flash is worth it
	kGhostBig = 256,			// cells changed since the pen was last down (a quarter) that are a new page
	kGhostBigPause = 1000,		// ms still after one of those
	kGhostAfter = 5000			// ms still after anything else: what newton starts with
};

class GhostCleaner
{
public:
			GhostCleaner()	{ SetSize(1, 1); }

	// the display's size, as it is turned now: nothing changed on it yet
	void	SetSize(long width, long height)
	{
		fWidth = width > 0 ? width : 1;
		fHeight = height > 0 ? height : 1;
		Cleaned();
	}

	// the panel was refreshed whole
	void	Cleaned(void)
	{
		memset(fCells, 0, sizeof(fCells));
		fChanged = fSincePen = 0;
		fLast = 0;
	}

	// [left, right) x [top, bottom) of the display was drawn again
	void	Changed(long left, long top, long right, long bottom, long long now)
	{
		if (left < 0) left = 0;
		if (top < 0) top = 0;
		if (right > fWidth) right = fWidth;
		if (bottom > fHeight) bottom = fHeight;
		if (left >= right || top >= bottom)
			return;
		long l = left * kGhostGrid / fWidth, r = (right - 1) * kGhostGrid / fWidth;
		long t = top * kGhostGrid / fHeight, b = (bottom - 1) * kGhostGrid / fHeight;
		// a small change (the clock, a line of status) does not put the
		// cleaning off: it might never come
		if (fChanged == 0 || (r - l + 1) * (b - t + 1) >= kGhostWorthIt)
			fLast = now;
		for (long y = t; y <= b; y++)
			for (long x = l; x <= r; x++)
			{
				unsigned char& cell = fCells[y * kGhostGrid + x];
				if ((cell & kEver) == 0)
					fChanged++;
				if ((cell & kSincePen) == 0)
					fSincePen++;
				cell = kEver | kSincePen;
			}
	}

	// the pen went down, or came up: somebody is busy, and what changes
	// from here is this stroke's or tap's doing
	void	Pen(long long now)
	{
		fLast = now;
		fSincePen = 0;
		for (long i = 0; i < kGhostGrid * kGhostGrid; i++)
			fCells[i] &= kEver;
	}

	// how long until the ghosts are to be cleared, ms (0: now), with the
	// screen to be still for `after` ms (0: never); -1 when there is nothing
	// to wait for
	long	Wait(long after, long long now) const
	{
		if (after <= 0 || fChanged < kGhostWorthIt)
			return -1;
		long pause = fSincePen >= kGhostBig && after > kGhostBigPause ? (long) kGhostBigPause : after;
		long long left = fLast + pause - now;
		return left > 0 ? (long) left : 0;
	}

private:
	enum { kEver = 1, kSincePen = 2 };		// changed since the last cleaning; since the pen

	long			fWidth, fHeight;
	unsigned char	fCells[kGhostGrid * kGhostGrid];
	long			fChanged, fSincePen;	// how many cells are each
	long long		fLast;					// when the screen was last busy, ms
};

#endif	/* __GHOSTCLEANER_H */
