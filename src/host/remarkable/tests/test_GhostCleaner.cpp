// When the panel's ghosts are cleared (host/remarkable/GhostCleaner.h): after
// the time asked for with the screen still, sooner after a new page, never
// for the clock alone, never when turned off; the pen puts it off.
#include "../GhostCleaner.h"

#include <stdio.h>

static int failures = 0;
#define EXPECT_EQ(a, b) do { long x = (a), y = (b); if (x != y) { failures++; fprintf(stderr, "FAIL %s:%d: %s is %ld, not %ld\n", __FILE__, __LINE__, #a, x, y); } } while (0)

int
main()
{
	const long after = 5000;
	GhostCleaner cleaner;
	cleaner.SetSize(318, 564);			// the Move's, at 3x
	EXPECT_EQ(cleaner.Wait(after, 100), -1);

	// a word written: the time asked for after the last of it
	cleaner.Pen(1000);
	cleaner.Changed(20, 60, 120, 100, 1100);
	cleaner.Pen(1500);
	EXPECT_EQ(cleaner.Wait(after, 1500), 5000);
	EXPECT_EQ(cleaner.Wait(after, 6000), 500);
	EXPECT_EQ(cleaner.Wait(after, 6500), 0);
	EXPECT_EQ(cleaner.Wait(after, 9000), 0);
	EXPECT_EQ(cleaner.Wait(0, 9000), -1);			// Never
	// another stroke puts it off
	cleaner.Pen(6400);
	EXPECT_EQ(cleaner.Wait(after, 6500), 4900);
	cleaner.Cleaned();
	EXPECT_EQ(cleaner.Wait(after, 20000), -1);

	// the clock's minute, for an hour: not worth a flash
	for (long minute = 0; minute < 60; minute++)
		cleaner.Changed(2, 2, 32, 12, 20000 + minute * 60000L);
	EXPECT_EQ(cleaner.Wait(after, 20000 + 60 * 60000L), -1);
	// and small changes do not put off the cleaning of a larger one
	cleaner.Cleaned();
	cleaner.Changed(20, 60, 120, 100, 1000);
	cleaner.Changed(2, 2, 32, 12, 5500);
	EXPECT_EQ(cleaner.Wait(after, 6000), 0);

	// an application opened by a tap, in pieces: the short pause
	cleaner.Cleaned();
	cleaner.Pen(1000);
	cleaner.Pen(1050);
	cleaner.Changed(0, 0, 318, 100, 1100);
	cleaner.Changed(0, 100, 318, 300, 1300);
	EXPECT_EQ(cleaner.Wait(after, 1300), 1000);
	EXPECT_EQ(cleaner.Wait(after, 2300), 0);
	// (a shorter time asked for is kept)
	EXPECT_EQ(cleaner.Wait(500, 1300), 500);
	// the pen back on the glass before it: the long one again
	cleaner.Pen(2000);
	EXPECT_EQ(cleaner.Wait(after, 2300), 4700);

	// half a page written, stroke by stroke, is not a new page
	cleaner.Cleaned();
	for (long i = 0; i < 100; i++)
	{
		cleaner.Pen(1000 + i * 100);
		long x = (i % 10) * 30, y = 40 + (i / 10) * 40;
		cleaner.Changed(x, y, x + 30, y + 40, 1050 + i * 100);
	}
	EXPECT_EQ(cleaner.Wait(after, 10950), 5000);

	// outside the display, empty, and the corners
	cleaner.SetSize(564, 318);
	cleaner.Changed(600, 10, 700, 20, 1);
	cleaner.Changed(10, 10, 10, 20, 1);
	EXPECT_EQ(cleaner.Wait(after, 1), -1);
	cleaner.Changed(-50, -50, 9999, 9999, 1);
	EXPECT_EQ(cleaner.Wait(after, 1), 1000);

	if (failures == 0)
		printf("test_GhostCleaner: all passed\n");
	return failures != 0;
}
