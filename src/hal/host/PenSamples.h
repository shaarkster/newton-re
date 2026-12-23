/*
	File:		hal/host/PenSamples.h

	Contains:	THostPenSamples, the points of the tablet's samples kept for a
				host window that draws the pen's line itself
				(HostTabletNextSample, HostTablet.h).

				Host only: no ROM counterpart.  Written by the sampling
				interrupt, read by one other thread; a fixed ring, so a
				reader fallen behind loses points, never memory, and the
				line starts again after the gap.  THostPenBatches, the other
				way about: a window's batches of pen places kept for the
				sampling interrupt.  Test: hal.PenSamples.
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


// The places of a pen whose window hands them over in batches, one a screen
// frame (Android), with the time of each: kept a sampling interval apart until
// the sampling interrupt takes them.  Looking only at where the pen is now, the
// interrupt found the same place twice and never saw the rest of a batch.
// The window's thread writes, the sampling interrupt reads.
class THostPenBatches
{
public:
	// a stroke's first place
	void	Down(long x8, long y8, double ms, double interval)
	{
		fDue = ms;
		fPoints.Break();
		Move(x8, y8, ms, interval);
	}

	// the next, kept when the interval has gone by since the last kept
	void	Move(long x8, long y8, double ms, double interval)
	{
		if (ms < fDue)
			return;
		// (on the beat while the pen keeps moving, so that the rate is the interval's)
		fDue = ms - fDue < interval ? fDue + interval : ms + interval;
		fPoints.Put((Clamp(x8) << 18) | (Clamp(y8) << 4));
	}

	bool	Take(long* x8, long* y8)	{ bool starts; return fPoints.Get(x8, y8, &starts); }

private:
	static uint32_t	Clamp(long v)		{ return v < 0 ? 0 : v > 0x3fff ? 0x3fff : (uint32_t) v; }

	THostPenSamples		fPoints;
	double				fDue = 0;			// (ms; the writer's)
};

#endif	/* __HOSTPENSAMPLES_H */
