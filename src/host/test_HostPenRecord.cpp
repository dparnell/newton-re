// Host unit test for host/HostPenRecord.cpp: what is recorded while it is on,
// and that the file reads back as HostPenReplay.cpp reads one (a line each,
// its first four numbers, hovers passed over) - with the pen's pressure,
// tilt and orientation and its own times where the host gives them.

#include <filesystem>
#include <string>
#include <vector>
#include "HostPenRecord.h"
#include "HostPasswordForm.h"
#include <stdio.h>
#include <string.h>

static int failures = 0;
#define EXPECT(cond) do { if (!(cond)) { failures++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

namespace fs = std::filesystem;

struct Event { long ms; int what; double x, y; int fields; double pressure, tilt, orientation; };

// every line, as HostPenReplay.cpp reads them (which then drops what 3);
// fields: how many numbers the line had
static std::vector<Event>
Read(const fs::path& path)
{
	std::vector<Event> events;
	FILE* f = fopen(path.string().c_str(), "r");
	char line[256];
	while (f != nullptr && fgets(line, sizeof(line), f) != nullptr)
	{
		Event e = {};
		e.fields = sscanf(line, "%ld %d %lf %lf %lf %lf %lf", &e.ms, &e.what, &e.x, &e.y, &e.pressure, &e.tilt, &e.orientation);
		EXPECT(e.fields == 4 || e.fields == 7);	// (no line the replay could not read)
		events.push_back(e);
	}
	if (f != nullptr)
		fclose(f);
	return events;
}

static std::vector<fs::path>
Files(const fs::path& dir, const char* start, const char* ending)
{
	std::vector<fs::path> found;
	for (const auto& entry : fs::directory_iterator(dir))
	{
		std::string name = entry.path().filename().string();
		if (name.rfind(start, 0) == 0 && name.size() > strlen(ending)
		 && name.compare(name.size() - strlen(ending), std::string::npos, ending) == 0)
			found.push_back(entry.path());
	}
	return found;
}

int
main()
{
	fs::path dir = fs::current_path() / "penrecord-test";
	fs::remove_all(dir);
	fs::create_directories(dir);

	// nowhere to record to, or nowhere that can be written: it stays off
	HostPenRecordSwitch(true);
	EXPECT(!HostPenRecording());
	HostPenRecordDirectory((dir / "missing").string().c_str());
	HostPenRecordSwitch(true);
	EXPECT(!HostPenRecording());

	// off: nothing is written
	HostPenRecordDirectory(dir.string().c_str());
	HostPenRecordDown(8, 8, 384, 512);
	HostPenRecordUp();
	HostPenRecordLine("before");
	EXPECT(fs::is_empty(dir));

	// on: from the next pen down, to an eighth of a pixel
	HostPenRecordSwitch(true);
	EXPECT(HostPenRecording());
	HostPenRecordMove(1, 1);			// (a stroke begun before it was on)
	HostPenRecordUp();
	HostPenRecordDown(801, 1602, 384, 512);
	HostPenRecordMove(809, 1600);
	HostPenRecordUp();
	HostPenRecordLine("read as \"the\"");
	// the display turned: a file of its own
	HostPenRecordDown(16, 24, 512, 384);
	HostPenRecordUp();
	HostPenRecordSwitch(false);
	EXPECT(!HostPenRecording());
	HostPenRecordDown(8, 8, 512, 384);
	HostPenRecordUp();
	HostPenRecordLine("after");

	std::vector<fs::path> upright = Files(dir, "pen-", "-384x512.log"), turned = Files(dir, "pen-", "-512x384.log"),
						  words = Files(dir, "words-", ".log");
	EXPECT(upright.size() == 1 && turned.size() == 1 && words.size() == 1);
	if (failures == 0)
	{
		std::vector<Event> e = Read(upright[0]);
		EXPECT(e.size() == 3);
		EXPECT(e.size() == 3 && e[0].what == 0 && e[0].x == 100.125 && e[0].y == 200.25);
		EXPECT(e.size() == 3 && e[1].what == 1 && e[1].x == 101.125 && e[1].y == 200.0 && e[2].what == 2);
		EXPECT(e.size() == 3 && e[0].ms <= e[1].ms && e[1].ms <= e[2].ms);
		EXPECT(Read(turned[0]).size() == 2);
		char line[64] = "", more[64];
		FILE* f = fopen(words[0].string().c_str(), "r");
		EXPECT(f != nullptr && fgets(line, sizeof(line), f) != nullptr && strcmp(line, "read as \"the\"\n") == 0);
		EXPECT(f != nullptr && fgets(more, sizeof(more), f) == nullptr);
		if (f != nullptr)
			fclose(f);
	}

	// a host that knows more (Android): each point's own time, its pressure,
	// tilt and orientation; the pen near the glass before it touches - a
	// hover, which opens the file - but not one reported in mid-stroke
	fs::remove_all(dir);
	fs::create_directories(dir);
	HostPenRecordSwitch(true);
	HostPenSample near, down, move, up;
	near.ms = 1000; near.pressure = 0; near.tilt = 0.5; near.orientation = -1.25;
	down.ms = 1010; down.pressure = 0.125; down.tilt = 0.5; down.orientation = -1.25;
	move.ms = 1018; move.pressure = 0.75; move.tilt = 0.625; move.orientation = -1.0;
	up.ms = 1030;
	HostPenRecordHover(800, 1600, 384, 512, &near);
	HostPenRecordDown(801, 1602, 384, 512, &down);
	HostPenRecordHover(900, 1700, 384, 512, &near);
	HostPenRecordMove(809, 1600, &move);
	HostPenRecordMove(810, 1601);		// (one the host knew nothing more of: four numbers, now)
	HostPenRecordUp(&up);
	HostPenRecordSwitch(false);
	upright = Files(dir, "pen-", "-384x512.log");
	EXPECT(upright.size() == 1);
	if (upright.size() == 1)
	{
		std::vector<Event> e = Read(upright[0]);
		EXPECT(e.size() == 5);
		if (e.size() == 5)
		{
			EXPECT(e[0].what == 3 && e[0].ms == 1000 && e[0].x == 100.0 && e[0].fields == 7 && e[0].pressure == 0
				   && e[0].tilt == 0.5 && e[0].orientation == -1.25);
			EXPECT(e[1].what == 0 && e[1].ms == 1010 && e[1].x == 100.125 && e[1].fields == 7 && e[1].pressure == 0.125);
			EXPECT(e[2].what == 1 && e[2].ms == 1018 && e[2].fields == 7 && e[2].pressure == 0.75 && e[2].tilt == 0.625
				   && e[2].orientation == -1.0);
			EXPECT(e[3].what == 1 && e[3].fields == 4 && e[3].x == 101.25);
			EXPECT(e[4].what == 2 && e[4].ms == 1030 && e[4].fields == 4);
		}
	}

	// nothing while a password's form is open, nor the rest of a stroke begun then
	fs::remove_all(dir);
	fs::create_directories(dir);
	HostPenRecordSwitch(true);
	gHostPasswordForms++;
	HostPenRecordHover(8, 8, 384, 512);
	HostPenRecordDown(8, 8, 384, 512);
	HostPenRecordMove(16, 16);
	HostPenRecordUp();
	HostPenRecordDown(24, 24, 384, 512);
	gHostPasswordForms--;
	HostPenRecordMove(32, 32);
	HostPenRecordUp();
	EXPECT(Files(dir, "pen-", ".log").empty());
	HostPenRecordDown(40, 40, 384, 512);
	HostPenRecordUp();
	HostPenRecordSwitch(false);
	upright = Files(dir, "pen-", "-384x512.log");
	EXPECT(upright.size() == 1 && Read(upright[0]).size() == 2);

	// on again at once: the first session's files are left as they were
	HostPenRecordSwitch(true);
	HostPenRecordSwitch(false);
	EXPECT(Files(dir, "words-", ".log").size() == 2);	// (the session above's and this one's)

	fs::remove_all(dir);
	printf(failures ? "%d FAILED\n" : "all passed\n", failures);
	return failures != 0;
}
