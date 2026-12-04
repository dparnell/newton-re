/*
	File:		recognition/RosettaCalls.cpp

	Contains:	HOST ONLY: the Rosetta engine's calls written to a file
				(RosettaCalls.h).  Nothing here is the ROM's.
*/

#include "RosettaCalls.h"
#include "Rosetta.h"
#include "NewtonMemory.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

static int		gQuiet = 0;
RosettaNetProbe	gRosettaNetProbe = nil;
RosettaSearchProbe	gRosettaSearchProbe = nil;

static FILE*
CallsFile(void)
{
	static int opened = 0;
	static FILE* file = nil;
	if (!opened)
	{
		opened = 1;
		const char* path = getenv("NEWTON_ROSETTA_CALLS");
		if (path != nil && path[0] != 0)
			file = fopen(path, "w");
	}
	return file;
}


Boolean
RosettaCallsOn(void)
{
	return CallsFile() != nil;
}


void
RosettaCallsQuiet(int delta)
{
	gQuiet += delta;
	if (gQuiet < 0)
		gQuiet = 0;
}


static FILE*
Writing(void)
{
	return gQuiet == 0 ? CallsFile() : nil;
}


void
RosettaCallsLine(const char* format, ...)
{
	FILE* f = Writing();
	if (f == nil)
		return;
	va_list args;
	va_start(args, format);
	vfprintf(f, format, args);
	va_end(args);
	fputc('\n', f);
	fflush(f);
}


// a dictionary's bytes as hex, - for none
static void
Dict(FILE* f, const char* name, Handle h)
{
	fprintf(f, " %s=", name);
	long size = h != nil ? GetHandleSize(h) : 0;
	if (h == nil || *h == nil || size <= 0)
	{
		fputc('-', f);
		return;
	}
	const unsigned char* p = (const unsigned char*) *h;
	for (long i = 0; i < size; i++)
		fprintf(f, "%02x", p[i]);
}


void
RosettaCallsArea(const RosettaAreaInfo* a)
{
	FILE* f = Writing();
	if (f == nil)
		return;
	fprintf(f, "A f00=%u f01=%u flags=%u base=%d boxleft=%d boxright=%d boxtop=%d boxbottom=%d"
			   " label=%u dictcount=%u smallheight=%u xspace=%u yspace=%u letterspace=%u symbols=",
			a->fField00, a->fField01, a->fFlags, a->fBase, a->fBoxLeft, a->fBoxRight, a->fBoxTop, a->fBoxBottom,
			a->fLabel, a->fDictCount, a->fSmallHeight, a->fXSpace, a->fYSpace, a->fLetterSpace);
	for (int i = 0; i < 8; i++)
		fprintf(f, "%08x", a->fSymbolSet[i]);
	fprintf(f, " map=");
	for (int i = 0; i < 5; i++)
		fprintf(f, "%s%d,%d", i ? "," : "", a->fMap[i][0], a->fMap[i][1]);
	Dict(f, "main", a->fMainDict);
	for (int i = 0; i < 5; i++)
	{
		char name[8];
		snprintf(name, sizeof(name), "d%d", i);
		Dict(f, name, a->fDicts[i]);
	}
	fputc('\n', f);
}


void
RosettaCallsClassify(ULong count, const FPoint* points, ULong start, ULong end)
{
	FILE* f = Writing();
	if (f == nil)
		return;
	fprintf(f, "C %lu %lu %lu", (unsigned long) count, (unsigned long) start, (unsigned long) end);
	for (ULong i = 0; i < count; i++)
		fprintf(f, " %d %d", (int) points[i].x, (int) points[i].y);
	fputc('\n', f);
}


void
RosettaCallsWords(char** words, const UniChar* scores, ULong strokes, ULong count)
{
	FILE* f = CallsFile();	// (answered from inside Classify, which is quiet)
	if (f == nil)
		return;
	fprintf(f, "W %lu", (unsigned long) strokes);
	for (ULong i = 0; i < count; i++)
		fprintf(f, " \"%s\"/%d", words[i], (int) scores[i]);
	fputc('\n', f);
	fflush(f);
}
