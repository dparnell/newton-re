/*
	File:		recognition/tools/rosettacalls.cpp

	Contains:	HOST TOOL: a record of the calls made into the Rosetta engine
				(NEWTON_ROSETTA_CALLS, recognition/RosettaCalls.h) played
				through the reconstruction's engine again, outside the OS,
				and the words it answers written as `W` lines - the same
				lines tools/newton-rom/analysis/rosettarom.py writes for the
				ROM's own engine, so that rosettacompare.py can set the two
				side by side (docs/recognition/README.md, "Rosetta against
				the ROM").

				rosettacalls <calls.txt> [-o words.txt] [--net] [--calls] [--spacing n]

				--net writes an `N` line for each time the classifier is run
				- the strokes, the nine numbers of geometry it was given, the
				net's 384 inputs and its 134 outputs - and an `S` line for
				each step of the search - the letter scores it was handed, the
				newest column as the step before left it and every column's
				costs - which
				rosettarom.py --net writes for the ROM's, to find the stage
				where the two first part (rosettacompare.py --net).

				--calls writes a `c` line before each call to classify - the
				points of the stroke, 0 for a pause - so that it can be seen
				whether a word was read while the writing went on or only
				once the pen had rested (the `W` lines after a `c 0`).

				--spacing n plays it with the writer's spacing slider at n:
				letterSpaceCursiveOption, 0 (widely spaced) to 9 (closely).

				Run it with NEWTON_ROM_BUGS=1 to compare with the ROM: the
				engine has a ROM bug the host fixes by default
				(SegmentSetWordSpacing).
*/

#include "Rosetta.h"
#include "RosEngine.h"
#include "ROMDictionaryData.h"
#include "ROMImport.h"
#include "NewtonMemory.h"
#include "NewtErrors.h"
#include "memory/host/KernelHeap.h"
#include "RosettaCalls.h"
#include "BPNet.h"
#include "Search.h"
#include "Segment.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static FILE*	gOut = nil;
static Boolean	gShowCalls = false;		// --calls
static long		gSpacing = -1;			// --spacing

static void
Words(char** words, UniChar* scores, ULong strokes, ULong count)
{
	fprintf(gOut, "W %lu", (unsigned long) strokes);
	for (ULong i = 0; i < count; i++)
		fprintf(gOut, " \"%s\"/%d", words[i], (int) scores[i]);
	fputc('\n', gOut);
	fflush(gOut);
}


static void
NetProbe(long strokes, const Fixed* geometry, const BPNet* net)
{
	fprintf(gOut, "N %ld", strokes);
	for (int i = 0; i < 9; i++)
		fprintf(gOut, " %d", (int) geometry[i]);
	fprintf(gOut, " in=");
	for (int i = 0; i < net->fInputCount; i++)
		fprintf(gOut, "%02x", net->fUnits[i]);
	fprintf(gOut, " out=");
	for (int i = 0; i < net->fOutputCount; i++)
		fprintf(gOut, "%02x", net->fOutputs[i]);
	fputc('\n', gOut);
}


// the letter scores a step of the search is handed, and the newest column
// as the step before left it: each reading's score, tail and flags
static void
SearchProbe(long index, Fixed confidence, long endsWord, const Fixed* probs, const Fixed* scratch,
			const RosSegment* seg)
{
	fprintf(gOut, "S %ld %d %ld segment=%d/%d/%d/%d/%d/%u/%u/%u/%d/%d/%d/%d probs=", index, (int) confidence, endsWord,
			seg->fFirstStroke, seg->fCount, seg->fField04, seg->fRealCount, (int) seg->fSeparation,
			seg->fHasDot, seg->fFragment, seg->fJoinsNext,
			(int) seg->fBounds.left, (int) seg->fBounds.top, (int) seg->fBounds.right, (int) seg->fBounds.bottom);
	for (int i = 0; i < 256; i++)
		fprintf(gOut, "%08x", (unsigned int) probs[i]);
	fprintf(gOut, " scratch=");
	for (int i = 0; i < 256; i++)
		fprintf(gOut, "%08x", (unsigned int) scratch[i]);
	SearchColumn* column = gSearchColumns != nil ? gSearchColumns[0] : nil;
	fprintf(gOut, " column=");
	if (column != nil)
		for (long i = 0; i < (long) column->fCount; i++)
			fprintf(gOut, "%s%d/%04x/%x", i ? "," : "", (int) column->fNodes[i]->fScore,
					(unsigned int) (UShort) column->fNodes[i]->fTail, (unsigned int) column->fNodes[i]->fField04);
	// every column's cost, its other cost, how far it jumps, how many
	// letters it stands for, and the cost of the word finished on it (- for none)
	fprintf(gOut, " costs=");
	for (long i = 0; gSearchColumns != nil && i < kSearchColumns; i++)
	{
		SearchColumn* c = gSearchColumns[i];
		fprintf(gOut, "%s%ld/%ld/%u/%u/", i ? "," : "", (long) (int) c->fCost, (long) (int) c->fAltCost,
				(unsigned) c->fJump, (unsigned) c->fRealCount);
		if (c->fWords != nil)
			fprintf(gOut, "%ld", (long) (int) c->fWords->fCost);
		else
			fputc('-', gOut);
	}
	fputc('\n', gOut);
}


static int
Hex(int c)
{
	return c <= '9' ? c - '0' : (c | 0x20) - 'a' + 10;
}

// a dictionary written as hex bytes (- for none) made a handle again
static Handle
DictHandle(const char* text)
{
	if (strcmp(text, "-") == 0)
		return nil;
	long size = (long) strlen(text) / 2;
	Handle h = NewHandle(size);
	if (h == nil)
		return nil;
	for (long i = 0; i < size; i++)
		((unsigned char*) *h)[i] = (unsigned char) (Hex(text[2 * i]) * 16 + Hex(text[2 * i + 1]));
	return h;
}

static void
SetArea(char* fields)
{
	RosettaAreaInfo area;
	memset(&area, 0, sizeof(area));
	for (char* f = strtok(fields, " \n"); f != nil; f = strtok(nil, " \n"))
	{
		char* eq = strchr(f, '=');
		if (eq == nil)
			continue;
		*eq = 0;
		const char* v = eq + 1;
		long n = atol(v);
		if (strcmp(f, "f00") == 0)				area.fField00 = (UByte) n;
		else if (strcmp(f, "f01") == 0)			area.fField01 = (UByte) n;
		else if (strcmp(f, "flags") == 0)		area.fFlags = (unsigned int) strtoul(v, nil, 10);
		else if (strcmp(f, "base") == 0)		area.fBase = (short) n;
		else if (strcmp(f, "boxleft") == 0)		area.fBoxLeft = (short) n;
		else if (strcmp(f, "boxright") == 0)	area.fBoxRight = (short) n;
		else if (strcmp(f, "boxtop") == 0)		area.fBoxTop = (short) n;
		else if (strcmp(f, "boxbottom") == 0)	area.fBoxBottom = (short) n;
		else if (strcmp(f, "label") == 0)		area.fLabel = (UByte) n;
		else if (strcmp(f, "dictcount") == 0)	area.fDictCount = (UByte) n;
		else if (strcmp(f, "smallheight") == 0)	area.fSmallHeight = (UByte) n;
		else if (strcmp(f, "xspace") == 0)		area.fXSpace = (UByte) n;
		else if (strcmp(f, "yspace") == 0)		area.fYSpace = (UByte) n;
		else if (strcmp(f, "letterspace") == 0)	area.fLetterSpace = (UByte) n;
		else if (strcmp(f, "symbols") == 0)
		{
			for (int i = 0; i < 8; i++)
			{
				char word[9];
				memcpy(word, v + 8 * i, 8);
				word[8] = 0;
				area.fSymbolSet[i] = (unsigned int) strtoul(word, nil, 16);
			}
		}
		else if (strcmp(f, "map") == 0)
		{
			const char* p = v;
			for (int i = 0; i < 10; i++)
			{
				area.fMap[i / 2][i % 2] = (short) strtol(p, (char**) &p, 10);
				if (*p == ',')
					p++;
			}
		}
		else if (strcmp(f, "main") == 0)		area.fMainDict = DictHandle(v);
		else if (f[0] == 'd' && f[1] >= '0' && f[1] <= '4' && f[2] == 0)
			area.fDicts[f[1] - '0'] = DictHandle(v);
	}
	if (gSpacing >= 0)
		area.fLetterSpace = (UByte) gSpacing;
	RosettaSetArea(&area);
}


int
main(int argc, char** argv)
{
	const char* in = nil;
	gOut = stdout;
	for (int i = 1; i < argc; i++)
	{
		if (strcmp(argv[i], "--net") == 0)
		{
			gRosettaNetProbe = NetProbe;
			gRosettaSearchProbe = SearchProbe;
		}
		else if (strcmp(argv[i], "-o") == 0 && i + 1 < argc)
			gOut = fopen(argv[++i], "w");
		else if (strcmp(argv[i], "--calls") == 0)
			gShowCalls = true;
		else if (strcmp(argv[i], "--spacing") == 0 && i + 1 < argc)
			gSpacing = strtol(argv[++i], nil, 10);
		else
			in = argv[i];
	}
	if (in == nil || gOut == nil)
	{
		fprintf(stderr, "usage: rosettacalls <calls.txt> [-o words.txt] [--net] [--calls] [--spacing 0-9]\n");
		return 2;
	}
	FILE* f = fopen(in, "r");
	if (f == nil)
	{
		fprintf(stderr, "rosettacalls: cannot open %s\n", in);
		return 1;
	}

	InitHostStandaloneHeap();
	if (ImportROMObjectsFromFile(NEWTON_OBJECTS) != noErr)
	{
		fprintf(stderr, "rosettacalls: cannot import %s\n", NEWTON_OBJECTS);
		return 1;
	}
	InitROMDictionaryData();

	// lines can be long: a stroke's points, a dictionary's bytes
	size_t room = 1 << 20;
	char* line = (char*) malloc(room);
	long number = 0;
	while (fgets(line, (int) room, f) != nil)
	{
		number++;
		size_t length = strlen(line);
		while (length > 0 && line[length - 1] != '\n' && !feof(f))
		{
			room *= 2;
			line = (char*) realloc(line, room);
			if (fgets(line + length, (int) (room - length), f) == nil)
				break;
			length = strlen(line);
		}
		char op = line[0];
		if (op == 'I')
		{
			long x = 0, y = 0;
			sscanf(line + 1, "%ld %ld", &x, &y);
			RosettaInitialize(x, y, Words);
		}
		else if (op == 'K')		RosettaAwaken();
		else if (op == 'V')		RosettaInitializeValues();
		else if (op == 'D')		RosettaDontClassify((ULong) strtoul(line + 1, nil, 10));
		else if (op == 'S')		RosettaSleep();
		else if (op == 'A')		SetArea(line + 1);
		else if (op == 'G')
		{
			Point lines[2];
			RosettaGetBaseLine(lines);
		}
		else if (op == 'C')
		{
			char* p = line + 1;
			unsigned long count = strtoul(p, &p, 10);
			unsigned long start = strtoul(p, &p, 10);
			unsigned long end = strtoul(p, &p, 10);
			FPoint* points = nil;
			if (count != 0)
			{
				points = (FPoint*) NewPtr((long) (count * sizeof(FPoint)));
				for (unsigned long i = 0; i < count; i++)
				{
					points[i].x = (Fixed) strtol(p, &p, 10);
					points[i].y = (Fixed) strtol(p, &p, 10);
				}
			}
			if (gShowCalls)
				fprintf(gOut, "c %lu\n", count);
			newton_try
			{
				RosettaClassify(count, points, start, end);
			}
			newton_catch_all
			{
				fprintf(gOut, "X line %ld: the engine threw %s\n", number, (const char*) CurrentException()->name);
			}
			end_try;
		}
	}
	return 0;
}
