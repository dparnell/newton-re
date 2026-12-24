/*
	File:		host/HostConsole.cpp

	Contains:	The terminal's lines, read outside the Newton (HostConsole.h).

	The reads are the system's own (ReadFile, read), not stdio's: a thread
	blocked in fgets holds stdin's lock, which exit() wants when it flushes
	the streams, and the program would not end.
*/

#include <thread>				// before anything else: a C header first upsets libc++'s locale support
#include <mutex>
#include <deque>
#include <string>
#include "HostConsole.h"
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <unistd.h>
#include <errno.h>
#endif

struct Console
{
	std::mutex				fLock;
	std::deque<std::string>	fLines;
	bool					fEnded = false;
};

// (never deleted: the reader may be blocked in a read when the program exits)
static Console*	gConsole = nullptr;


// Some bytes of the input: how many, 0 or less at its end.
static long
ReadSome(char* buffer, long size)
{
#ifdef _WIN32
	DWORD got = 0;
	if (!ReadFile(GetStdHandle(STD_INPUT_HANDLE), buffer, (DWORD) size, &got, nullptr))
		return 0;
	return (long) got;
#else
	long got;
	do
		got = read(0, buffer, size);
	while (got < 0 && errno == EINTR);
	return got;
#endif
}


static void
ReadLines(Console* console)
{
	std::string line;
	char buffer[512];
	long got;
	while ((got = ReadSome(buffer, sizeof(buffer))) > 0)
		for (long i = 0; i < got; i++)
		{
			if (buffer[i] == '\n')
			{
				std::lock_guard<std::mutex> hold(console->fLock);
				console->fLines.push_back(line);
				line.clear();
			}
			else if (buffer[i] != '\r')
				line += buffer[i];
		}
	std::lock_guard<std::mutex> hold(console->fLock);
	if (!line.empty())
		console->fLines.push_back(line);
	console->fEnded = true;
}


void
HostConsoleStart(void)
{
	if (gConsole != nullptr)
		return;
	gConsole = new Console;
	std::thread(ReadLines, gConsole).detach();
}


int
HostConsoleReadLine(char* line, long size)
{
	if (gConsole == nullptr)
		return 0;
	std::lock_guard<std::mutex> hold(gConsole->fLock);
	if (gConsole->fLines.empty())
		return gConsole->fEnded ? -1 : 0;
	strncpy(line, gConsole->fLines.front().c_str(), size - 1);
	line[size - 1] = 0;
	gConsole->fLines.pop_front();
	return 1;
}
