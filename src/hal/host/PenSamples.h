/*
	File:		hal/host/PenSamples.h

	Contains:	THostPenSamples, the points of the tablet's samples kept for a
				host window that draws the pen's line itself
				(HostTabletNextSample, HostTablet.h).

				Host only: no ROM counterpart.  Written by the sampling
				interrupt, read by one other thread; a fixed ring, so a
				reader fallen behind loses points, never memory, and the
				line starts again after the gap.  Test: hal.PenSamples.
*/

#ifndef __HOSTPENSAMPLES_H
#define __HOSTPENSAMPLES_H

#include <atomic>
#include <stdint.h>

class THostPenSamples
{
public:
	enum { kPoints = 256 };					// (three seconds of samples at 80 a second)

	// the next point kept starts a line (a pen-down; a sample that is no point)
	void	Break(void)						{ fStarts = true; }

	// a sample word's point kept: the word packs x and y in eighths of a
	// pixel (TMainTabletDriver::Convert); no room, and the point is lost
	// and the line breaks there
	void	Put(uint32_t word)
	{
		unsigned w = fWritten.load(std::memory_order_relaxed);
		if (w - fRead.load(std::memory_order_acquire) >= kPoints)
		{
			fStarts = true;
			return;
		}
		Point& p = fPoints[w % kPoints];
		p.x8 = (long) (word >> 18);
		p.y8 = (long) ((word >> 4) & 0x3fff);
		p.starts = fStarts;
		fStarts = false;
		fWritten.store(w + 1, std::memory_order_release);
	}

	// ==> whether there was a point, taken in order
	bool	Get(long* x8, long* y8, bool* starts)
	{
		unsigned r = fRead.load(std::memory_order_relaxed);
		if (r == fWritten.load(std::memory_order_acquire))
			return false;
		const Point& p = fPoints[r % kPoints];
		*x8 = p.x8;
		*y8 = p.y8;
		*starts = p.starts;
		fRead.store(r + 1, std::memory_order_release);
		return true;
	}

private:
	struct Point { long x8, y8; bool starts; };
	Point					fPoints[kPoints];
	std::atomic<unsigned>	fWritten{0}, fRead{0};
	bool					fStarts = true;		// (the writer's)
};

#endif	/* __HOSTPENSAMPLES_H */
