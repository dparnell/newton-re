// HostUTF8 test: UTF-8 to NewtonScript strings and back, and text whose last
// character is cut short, which is read no further than its end: each text
// lies right before a page that may not be read.

#include "HostUTF8.h"
#include "ObjectHeap.h"
#include "Interpreter.h"
#include "ROMImport.h"
#include "Unicode.h"
#include "memory/host/KernelHeap.h"

#include <stdio.h>
#include <string.h>
#ifndef _WIN32
#include <sys/mman.h>
#include <unistd.h>
#endif

static int failures = 0;
#define EXPECT(cond) do { if (!(cond)) { failures++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

// the text with its 0 as the last byte that may be read (Windows: as it is)
static const char*
AtTheEnd(const char* text)
{
#ifdef _WIN32
	return text;
#else
	static char* end = nullptr;
	if (end == nullptr)
	{
		const long page = sysconf(_SC_PAGESIZE);
		char* pages = (char*) mmap(nullptr, 2 * page, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
		if (pages == (char*) MAP_FAILED || mprotect(pages + page, page, PROT_NONE) != 0)
		{
			EXPECT(!"no page to guard the text with");
			return text;
		}
		end = pages + page;
	}
	const size_t size = strlen(text) + 1;
	return (const char*) memcpy(end - size, text, size);
#endif
}

// whether the text becomes the units
static bool
Becomes(const char* utf8, const UniChar* units, long count)
{
	RefVar string(HostStringOfUTF8(AtTheEnd(utf8)));
	if (!IsString(string) || (long) Length(string) != (count + 1) * (long) sizeof(UniChar))
		return false;
	return memcmp(GetCString(string), units, count * sizeof(UniChar)) == 0;
}

#define BECOMES(utf8, ...) do { const UniChar units[] = { __VA_ARGS__ }; EXPECT(Becomes(utf8, units, sizeof(units) / sizeof(units[0]))); } while (0)

static void
TestWhole()
{
	EXPECT(Becomes("", nullptr, 0));
	BECOMES("a\xC3\xA9", 'a', 0xE9);
	BECOMES("\xE2\x82\xAC!", 0x20AC, '!');
	BECOMES("\xF0\x9F\x98\x80", 0xD83D, 0xDE00);
	char back[16];
	HostUTF8Of(RefVar(HostStringOfUTF8("a\xE2\x82\xAC\xF0\x9F\x98\x80")), back, sizeof(back));
	EXPECT(strcmp(back, "a\xE2\x82\xAC\xF0\x9F\x98\x80") == 0);
}

// a malformed byte is taken as itself
static void
TestCutShort()
{
	BECOMES("a\xC3", 'a', 0xC3);
	BECOMES("a\xE2", 'a', 0xE2);
	BECOMES("a\xE2\x82", 'a', 0xE2, 0x82);
	BECOMES("a\xF0", 'a', 0xF0);
	BECOMES("a\xF0\x9F", 'a', 0xF0, 0x9F);
	BECOMES("a\xF0\x9F\x98", 'a', 0xF0, 0x9F, 0x98);
	BECOMES("\xE2z\x80", 0xE2, 'z', 0x80);
}

int
main()
{
	InitHostStandaloneHeap();
	if (ImportROMObjectsFromFile(NEWTON_OBJECTS) != noErr)
	{
		printf("test_HostUTF8: cannot import %s\n", NEWTON_OBJECTS);
		return 1;
	}
	gObjectHeapSize = 0x100000;
	InitObjects();
	TestWhole();
	TestCutShort();
	printf("test_HostUTF8: %d failure(s)\n", failures);
	return failures != 0;
}
