// The tablet samples' points kept for a host window (hal/host/PenSamples.h):
// a word's x and y unpacked, points taken in order, the first after a break
// marked, and a reader fallen behind losing points (the line breaking
// there), never more than the ring holds.

#include "PenSamples.h"

#include <stdio.h>

static int failures = 0;
#define EXPECT(cond) do { if (!(cond)) { failures++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

static uint32_t
Word(long x8, long y8)					// (TMainTabletDriver::Convert's packing)
{
	return ((uint32_t) x8 << 18) | ((uint32_t) y8 << 4) | 2;
}

int
main()
{
	static THostPenSamples samples;
	long x8, y8;
	bool starts;
	EXPECT(!samples.Get(&x8, &y8, &starts));

	// unpacked, in order, the first one starting a line
	samples.Put(Word(16383, 0));
	samples.Put(Word(0, 16383));
	samples.Put(Word(1234, 5678));
	EXPECT(samples.Get(&x8, &y8, &starts) && x8 == 16383 && y8 == 0 && starts);
	EXPECT(samples.Get(&x8, &y8, &starts) && x8 == 0 && y8 == 16383 && !starts);
	EXPECT(samples.Get(&x8, &y8, &starts) && x8 == 1234 && y8 == 5678 && !starts);
	EXPECT(!samples.Get(&x8, &y8, &starts));

	// a break: the next point starts a line again
	samples.Break();
	samples.Put(Word(1, 2));
	samples.Put(Word(3, 4));
	EXPECT(samples.Get(&x8, &y8, &starts) && x8 == 1 && starts);
	EXPECT(samples.Get(&x8, &y8, &starts) && x8 == 3 && !starts);

	// full: the ring keeps what it holds, loses the rest, and the next point
	// kept after room is made starts a line
	for (long i = 0; i < THostPenSamples::kPoints + 10; i++)
		samples.Put(Word(i, i));
	long got = 0;
	bool ordered = true;
	while (samples.Get(&x8, &y8, &starts))
	{
		ordered = ordered && x8 == got && y8 == got && starts == false;
		got++;
	}
	EXPECT(got == THostPenSamples::kPoints && ordered);
	samples.Put(Word(7, 7));
	EXPECT(samples.Get(&x8, &y8, &starts) && x8 == 7 && starts);

	// round the ring again and again, a point taken as each is put
	for (long i = 0; i < 100000; i++)
	{
		samples.Put(Word(i & 0x3fff, 1));
		EXPECT(samples.Get(&x8, &y8, &starts) && x8 == (i & 0x3fff));
	}

	// a pen in batches: 2 ms apart, a batch each 22 ms, looked at each 12.5 ms:
	// each place once, a sampling interval apart, none left behind
	static THostPenBatches pen;
	EXPECT(!pen.Take(&x8, &y8));
	const double interval = 12.5;
	pen.Down(100, 50, 1000, interval);
	long taken = 0, last = -1;
	bool apart = true;
	double looked = 1000;
	for (long ms = 2; ms <= 2200; ms += 2)
	{
		pen.Move(100 + ms, 50, 1000 + ms, interval);
		if (ms % 22 != 0)
			continue;
		for (; looked <= 1000 + ms; looked += interval)
			while (pen.Take(&x8, &y8))
			{
				apart = apart && y8 == 50 && (last < 0 ? x8 == 100 : x8 - last >= 12 && x8 - last <= 14);
				last = x8;
				taken++;
			}
	}
	EXPECT(apart);
	EXPECT(taken >= 174 && taken <= 177);		// (2.2 s at 80 a second)

	// a pen that stops and goes on: kept at once, and no burst to catch up
	pen.Move(5000, 50, 9000, interval);
	pen.Move(5001, 50, 9002, interval);
	EXPECT(pen.Take(&x8, &y8) && x8 == 5000 && !pen.Take(&x8, &y8));

	// off the window's edge; the next stroke's first place is always kept
	pen.Down(-3, 20000, 9003, interval);
	EXPECT(pen.Take(&x8, &y8) && x8 == 0 && y8 == 0x3fff);

	if (failures == 0)
		printf("test_PenSamples: all passed\n");
	else
		printf("test_PenSamples: %d failures\n", failures);
	return failures != 0;
}
