// Whether a touch may be the pen (host/remarkable/PalmGuard.h): refused
// while the Marker hovers and for the hold-off after it leaves; refused
// while a large contact or one the device calls a palm is on the glass and
// for the hold-off after it lifts; a finger's small contact alone is let
// through.  The sizes are those measured on a Paper Pro Move (a finger's
// major 12, a palm's 21 to 33).
#include "../PalmGuard.h"

#include <stdio.h>

static int failures = 0;
#define EXPECT(cond) do { if (!(cond)) { failures++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)


static void
Contact(PalmGuard& guard, int slot, int id, long long ms)
{
	guard.Slot(slot);
	guard.TrackingId(id, ms);
}


static void
TestNothing(void)
{
	PalmGuard guard;
	EXPECT(guard.Refuses(0) == PalmGuard::kNotRefused);
	EXPECT(guard.Refuses(100000) == PalmGuard::kNotRefused);
}


static void
TestMarker(void)
{
	PalmGuard guard;
	guard.MarkerRange(true, 1000);
	EXPECT(guard.Refuses(1000) == PalmGuard::kMarkerInRange);
	EXPECT(guard.Refuses(60000) == PalmGuard::kMarkerInRange);		// (hovering is not timed out)
	guard.MarkerRange(false, 60000);
	EXPECT(guard.Refuses(60000) == PalmGuard::kMarkerJustLeft);
	EXPECT(guard.Refuses(60799) == PalmGuard::kMarkerJustLeft);
	EXPECT(guard.Refuses(60800) == PalmGuard::kNotRefused);
	// leaving range without having come into it is no event
	PalmGuard fresh;
	fresh.MarkerRange(false, 5000);
	EXPECT(fresh.Refuses(5000) == PalmGuard::kNotRefused);
}


static void
TestFinger(void)
{
	PalmGuard guard;
	Contact(guard, 0, 900, 1000);
	guard.Major(12);
	guard.ToolType(0);
	EXPECT(guard.Refuses(1000) == PalmGuard::kNotRefused);
	guard.Major(16);							// (one of the Move's taps reached 16)
	EXPECT(guard.Refuses(1050) == PalmGuard::kNotRefused);
	Contact(guard, 0, -1, 1200);
	EXPECT(guard.Refuses(1200) == PalmGuard::kNotRefused);	// (a finger lifting holds nothing off)
}


static void
TestPalmBySize(void)
{
	PalmGuard guard;
	Contact(guard, 0, 887, 1000);
	guard.Major(0);								// (edge first)
	EXPECT(guard.Refuses(1000) == PalmGuard::kNotRefused);
	guard.Major(25);
	EXPECT(guard.Refuses(1010) == PalmGuard::kPalmOnGlass);
	guard.Major(12);							// (shrinking as it lifts: still a palm)
	EXPECT(guard.Refuses(3000) == PalmGuard::kPalmOnGlass);
	// a finger of the other hand while the palm rests: refused too
	Contact(guard, 1, 888, 3100);
	guard.Major(12);
	EXPECT(guard.Refuses(3100) == PalmGuard::kPalmOnGlass);
	Contact(guard, 1, -1, 3200);
	guard.Slot(0);
	guard.TrackingId(-1, 5000);
	EXPECT(guard.Refuses(5000) == PalmGuard::kPalmJustLifted);
	EXPECT(guard.Refuses(5799) == PalmGuard::kPalmJustLifted);
	EXPECT(guard.Refuses(5800) == PalmGuard::kNotRefused);
	// the slot's next contact starts afresh
	Contact(guard, 0, 889, 9000);
	guard.Major(12);
	EXPECT(guard.Refuses(9000) == PalmGuard::kNotRefused);
}


static void
TestPalmByTool(void)
{
	PalmGuard guard;
	Contact(guard, 3, 833, 1000);
	guard.Major(12);
	guard.ToolType(PalmGuard::kToolPalm);
	EXPECT(guard.Refuses(1000) == PalmGuard::kPalmOnGlass);
}


static void
TestSlots(void)
{
	PalmGuard guard;
	// a slot past what is kept is ignored rather than written past the end
	guard.Slot(40);
	guard.TrackingId(5, 100);
	guard.Major(30);
	EXPECT(guard.Refuses(100) == PalmGuard::kNotRefused);
	// a major for a slot with no contact is not a palm
	guard.Slot(2);
	guard.Major(30);
	EXPECT(guard.Refuses(100) == PalmGuard::kNotRefused);
}


static void
TestContacts(void)
{
	PalmGuard guard;
	EXPECT(guard.Contacts() == -1);			// (nothing from the device yet)
	Contact(guard, 0, 10, 100);
	EXPECT(guard.Contacts() == 1);
	Contact(guard, 1, 11, 110);
	EXPECT(guard.Contacts() == 2);
	Contact(guard, 0, -1, 200);
	EXPECT(guard.Contacts() == 1);
	Contact(guard, 1, -1, 210);
	EXPECT(guard.Contacts() == 0);
}


int
main(void)
{
	TestContacts();
	TestNothing();
	TestMarker();
	TestFinger();
	TestPalmBySize();
	TestPalmByTool();
	TestSlots();
	if (failures > 0)
	{
		fprintf(stderr, "test_PalmGuard: %d failed\n", failures);
		return 1;
	}
	printf("test_PalmGuard: all passed\n");
	return 0;
}
