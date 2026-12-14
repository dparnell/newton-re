// Host unit test for host/HostPenRecord.cpp: what is recorded while it is on,
// and that the file reads back as HostPenReplay.cpp reads one.

#include <filesystem>
#include <string>
#include <vector>
#include "HostPenRecord.h"
#include <stdio.h>
#include <string.h>

static int failures = 0;
#define EXPECT(cond) do { if (!(cond)) { failures++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

namespace fs = std::filesystem;

struct Event { long ms; int what; double x, y; };

static std::vector<Event>
Read(const fs::path& path)
{
	std::vector<Event> events;
	FILE* f = fopen(path.string().c_str(), "r");
	Event e;
	while (f != nullptr && fscanf(f, "%ld %d %lf %lf", &e.ms, &e.what, &e.x, &e.y) == 4)
		events.push_back(e);
	if (f != nullptr)
	{
		EXPECT(feof(f));				// (to the end: no line the replay would stop at)
		fclose(f);
	}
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

	// on again at once: the first session's files are left as they were
	HostPenRecordSwitch(true);
	HostPenRecordSwitch(false);
	EXPECT(Files(dir, "words-", ".log").size() == 2);

	fs::remove_all(dir);
	printf(failures ? "%d FAILED\n" : "all passed\n", failures);
	return failures != 0;
}
