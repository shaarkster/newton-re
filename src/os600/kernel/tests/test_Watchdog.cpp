// Host unit test for the watchdog's look (os600/kernel/host/TaskRuntime.h,
// HostWatchLook): a stopped machine is reported once, one at rest never.

#include "host/TaskRuntime.h"

#include <stdio.h>

static int failures = 0;
#define EXPECT(cond) do { if (!(cond)) { failures++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

// so many looks a second apart with nothing changing: ==> how many reports
static long Looks(HostWatch* watch, long count, unsigned long handovers, ULong activity, Boolean idle, Boolean off)
{
	long reports = 0;
	while (count-- > 0)
		reports += HostWatchLook(watch, handovers, activity, idle, off, 10) ? 1 : 0;
	return reports;
}

int main()
{
	HostWatch watch = { 5, 0, 0, false };

	// a task that keeps the baton: at the tenth look, and once only
	EXPECT(Looks(&watch, 9, 5, 0, false, false) == 0);
	EXPECT(Looks(&watch, 1, 5, 0, false, false) == 1 && watch.fQuiet == 10);
	EXPECT(Looks(&watch, 100, 5, 0, false, false) == 0);
	// the baton handed on, and stopped again: another report
	EXPECT(Looks(&watch, 1, 6, 0, false, false) == 0);
	EXPECT(Looks(&watch, 10, 6, 0, false, false) == 1);

	// idle, or switched off: nothing, however long
	EXPECT(Looks(&watch, 1000, 7, 0, true, false) == 0);
	EXPECT(Looks(&watch, 1000, 7, 0, false, true) == 0);
	// the pen while it is off is no stop either
	EXPECT(Looks(&watch, 1000, 7, 3, false, true) == 0);

	// a rest does not count towards a stop after it
	EXPECT(Looks(&watch, 1, 8, 3, true, false) == 0);
	EXPECT(Looks(&watch, 9, 8, 3, true, false) == 0);
	EXPECT(Looks(&watch, 9, 8, 3, false, false) == 0);
	EXPECT(Looks(&watch, 1, 8, 3, false, false) == 1);

	// idle, but no task ran for what the user did: a stop
	EXPECT(Looks(&watch, 1, 9, 3, true, false) == 0);
	EXPECT(Looks(&watch, 9, 9, 4, true, false) == 0);
	EXPECT(Looks(&watch, 1, 9, 4, true, false) == 1);
	// answered: at rest again
	EXPECT(Looks(&watch, 1000, 10, 4, true, false) == 0);

	if (failures == 0)
		printf("all watchdog tests passed\n");
	return failures != 0;
}
