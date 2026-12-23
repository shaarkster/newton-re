/*
	File:		host/HostPenReplay.cpp

	Contains:	A recorded pen played back (HostPenReplay.h).
*/

#include <thread>				// before anything else: a C header first upsets libc++'s locale support
#include <atomic>
#include <chrono>
#include <vector>
#include "HostPenReplay.h"
#include "HostWindow.h"
#include <stdio.h>
#include <stdlib.h>

struct PenEvent { long ms; int what; double x, y; };

// the window's pen shims (host/HostKeyboard.cpp), in eighths of a pixel
extern "C" {
void	HostWindowPenDownFine(long x8, long y8);
void	HostWindowPenMoveFine(long x8, long y8);
void	HostWindowPenDownAt(long x8, long y8, double ms);
void	HostWindowPenMoveAt(long x8, long y8, double ms);
void	HostWindowPenUp(void);
}

static std::atomic<bool>	gReplayDone(true);
static std::vector<PenEvent>*	gReplay = nullptr;

static long	PlayEvents(std::vector<PenEvent>* events);

long
HostPenReplayStart(const char* path)
{
	FILE* f = fopen(path, "r");
	if (f == nullptr)
		return -1;
	std::vector<PenEvent>* events = new std::vector<PenEvent>;
	PenEvent e;
	// a line each; what follows the fourth number (a pressure, a tilt) is
	// not played, nor is a hover (what 3: the pen near the glass)
	char line[256];
	while (fgets(line, sizeof(line), f) != nullptr)
		if (sscanf(line, "%ld %d %lf %lf", &e.ms, &e.what, &e.x, &e.y) == 4 && e.what != 3)
			events->push_back(e);
	fclose(f);
	return PlayEvents(events);
}


long
HostPenTapStart(double x, double y)
{
	std::vector<PenEvent>* events = new std::vector<PenEvent>;
	events->push_back(PenEvent{ 0, 0, x, y });
	events->push_back(PenEvent{ 60, 1, x, y });
	events->push_back(PenEvent{ 150, 2, x, y });
	return PlayEvents(events);
}


// the events played on a thread of their own (one playing at a time)
static long
PlayEvents(std::vector<PenEvent>* events)
{
	if (gReplay != nullptr && !gReplayDone.load())
	{
		delete events;
		return -1;					// one at a time
	}
	delete gReplay;
	gReplay = events;
	gReplayDone.store(false);
	std::thread([events]() {
		// (this thread is none of the machine's: the pen shims only write
		// the panel's state, which the tablet driver samples)
		auto start = std::chrono::steady_clock::now();
		// NEWTON_PENREPLAY_WHOLE: the points cut to whole pixels, as the
		// reMarkable window gave them before it passed eighths on
		const bool whole = getenv("NEWTON_PENREPLAY_WHOLE") != nullptr;
		// NEWTON_PENREPLAY_BATCH=ms: the moves handed over that often, all
		// there are, with their times, as Android's window does (22 on the
		// Boox Note Mini C); NEWTON_PENREPLAY_LATEST: without their times,
		// as it did before
		const char* batching = getenv("NEWTON_PENREPLAY_BATCH");
		const long batch = batching != nullptr ? atol(batching) : 0;
		const bool latest = getenv("NEWTON_PENREPLAY_LATEST") != nullptr;
		long first = events->empty() ? 0 : (*events)[0].ms;
		for (size_t i = 0; i < events->size(); i++)
		{
			const PenEvent& p = (*events)[i];
			long due = p.ms - first;
			if (batch > 0 && p.what == 1)
				due = (due / batch + 1) * batch;
			// (what is left of a stroke comes before its pen-up)
			for (size_t j = i + 1; batch > 0 && p.what == 1 && j < events->size() && (*events)[j].ms - first < due; j++)
				if ((*events)[j].what != 1)
				{
					due = (*events)[j].ms - first;
					break;
				}
			std::this_thread::sleep_until(start + std::chrono::milliseconds(due));
			long x8 = whole ? ((long) p.x) * 8 : (long) (p.x * 8.0 + 0.5);
			long y8 = whole ? ((long) p.y) * 8 : (long) (p.y * 8.0 + 0.5);
			const bool timed = batch > 0 && !latest;
			if (p.what == 0)
				timed ? HostWindowPenDownAt(x8, y8, p.ms) : HostWindowPenDownFine(x8, y8);
			else if (p.what == 1)
				timed ? HostWindowPenMoveAt(x8, y8, p.ms) : HostWindowPenMoveFine(x8, y8);
			else
				HostWindowPenUp();
		}
		gReplayDone.store(true);
	}).detach();
	return (long) events->size();
}


bool
HostPenReplayDone(void)
{
	return gReplayDone.load();
}
