/*
	File:		recognition/WordReader.cpp

	Contains:	HOST ONLY: the host's word reader - WordReader.h.
*/

#include "WordReader.h"
#include "WordChooser.h"
#include "Newton.h"
#include "Unicode.h"

#include <string.h>
#include <stdlib.h>

static const SWordReader*	gHost = nil;
static const SWordReader*	gInk = nil;
static long					gBy = kWordsByRosetta;
static bool					gComparing = false;
static bool					gHostOn = false, gInkOn = false;
static bool					gRescueInk = false;


const SWordReader*	HostWordReader(void)			{ return gHost; }
const SWordReader*	InkWordReader(void)				{ return gInk; }
long				WordsBy(void)					{ return gBy; }
bool				ComparingWordReaders(void)		{ return gComparing; }
void				RescueInk(bool on)				{ gRescueInk = on; }
bool				RescuingInk(void)				{ return gRescueInk; }


static void
Turn(const SWordReader* reader, bool* is, bool on)
{
	if (reader == nil || *is == on)
		return;
	*is = on;
	if (reader->fUse != nil)
		reader->fUse(on);
}


// Each reader is turned on while it is used or compared
static void
TurnReaders(void)
{
	Turn(gHost, &gHostOn, gComparing || gBy == kWordsByHost);
	Turn(gInk, &gInkOn, gComparing || gBy == kWordsByBoth || gBy == kWordsByInkReader);
}


void
SetHostWordReader(const SWordReader* reader)
{
	Turn(gHost, &gHostOn, false);
	gHost = reader;
	UseWordsBy(gBy);
}


void
SetInkWordReader(const SWordReader* reader)
{
	Turn(gInk, &gInkOn, false);
	gInk = reader;
	UseWordsBy(gBy);
}


bool
CanReadWordsBy(long by)
{
	switch (by)
	{
	case kWordsByRosetta:	return true;
	case kWordsByBoth:		return gInk != nil && gInk->fChances && HaveWordChooser();
	case kWordsByInkReader:	return gInk != nil;
	case kWordsByHost:		return gHost != nil;
	default:				return false;
	}
}


void
UseWordsBy(long by)
{
	gBy = CanReadWordsBy(by) ? by : (long) kWordsByRosetta;
	TurnReaders();
}


void
CompareWordReaders(bool on)
{
	gComparing = on;
	TurnReaders();
}


long
MergeReaderWords(const WordReaderAnswer* answer, char** words, const unsigned short* scores, long count,
				 const char** out, unsigned short* outScores, long room)
{
	unsigned short best = count > 0 ? scores[0] : 0;
	long n = 0;
	for (long i = 0; i < answer->fCount && n < room; i++)
	{
		out[n] = answer->fWords[i];
		outScores[n++] = best;
	}
	long read = n;
	for (long i = 0; i < count && n < room; i++)
	{
		bool said = false;
		for (long j = 0; j < read; j++)
			said = said || strcmp(out[j], words[i]) == 0;
		if (said)
			continue;
		out[n] = words[i];
		outScores[n++] = scores[i];
	}
	return n;
}


// The letters of the best reading, 0 when it is not a word and perhaps
// punctuation after it
static long
WordLetters(const WordReaderAnswer* answer)
{
	if (answer->fCount < 1)
		return 0;
	const unsigned char* p = (const unsigned char*) answer->fWords[0];
	long letters = 0;
	for (; *p != 0; p++)
	{
		// (Mac Roman: its accented letters are these three runs, and a few more)
		bool letter = (*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= 0x80 && *p <= 0x9f)
					|| *p == 0xae || *p == 0xaf || *p == 0xbe || *p == 0xbf || (*p >= 0xcb && *p <= 0xcf)
					|| *p == 0xd8 || *p == 0xd9 || (*p >= 0xe5 && *p <= 0xef) || (*p >= 0xf1 && *p <= 0xf4);
		if (letter)
			letters++;
		else if (letters == 0 || (*p != '\'' && *p != '-'))
			break;
	}
	return strspn((const char*) p, ".,;:!?\"')") == strlen((const char*) p) ? letters : 0;
}


bool
ReaderWordRescues(const WordReaderAnswer* answer)
{
	return WordLetters(answer) >= 2;
}


bool
ReaderWordRescuesSurely(const WordReaderAnswer* answer)
{
	return WordLetters(answer) >= kSureRescueLetters && answer->fChances[0] >= kSureRescueChance;
}


#pragma mark -
/*--------------------------------------------------------------------
	MyScript's JSON, as much of it as a word needs:
		{"result": {"label": "the", "words": [
			{"label": "the", "candidates": ["the", "The"]}, ...]}}
--------------------------------------------------------------------*/

const long kMaxText = 200;			// a longer string is cut: no word is

// A walk over a JSON text.  Anything malformed ends it.
struct JSONWalk
{
	const char*	p;
	bool		bad;

	char Peek(void)
	{
		while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')
			p++;
		return *p;
	}
	bool Take(char c)
	{
		if (Peek() != c)
			return false;
		p++;
		return true;
	}
	// a string ==> in `text`, UniChars
	void String(UniChar* text)
	{
		long n = 0;
		text[0] = 0;
		if (!Take('"'))
		{
			bad = true;
			return;
		}
		while (*p != '"')
		{
			unsigned long c = (unsigned char) *p;
			if (c == 0)
			{
				bad = true;
				return;
			}
			p++;
			if (c == '\\')
			{
				c = (unsigned char) *p;
				if (c == 0)
				{
					bad = true;
					return;
				}
				p++;
				if (c == 'n') c = '\n';
				else if (c == 't') c = '\t';
				else if (c == 'r') c = '\r';
				else if (c == 'b') c = 8;
				else if (c == 'f') c = 12;
				else if (c == 'u')
				{
					char hex[5] = { 0 };
					for (int i = 0; i < 4 && *p != 0; i++)
						hex[i] = *p++;
					c = strtoul(hex, nil, 16);
				}
			}
			else if (c >= 0xC0)
			{
				int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : 1;
				c &= 0x3F >> more;
				for (; more > 0 && (*p & 0xC0) == 0x80; more--)
					c = c << 6 | (*p++ & 0x3F);
			}
			if (n < kMaxText - 1)
				text[n++] = (UniChar) (c > 0xFFFF ? 0xFFFD : c);
		}
		p++;
		text[n] = 0;
	}
	// any value, passed over
	void Skip(int depth = 0)
	{
		char c = Peek();
		UniChar text[kMaxText];
		if (bad || depth > 30)
			bad = true;
		else if (c == '"')
			String(text);
		else if (c == '{' || c == '[')
		{
			char end = c == '{' ? '}' : ']';
			p++;
			if (Take(end))
				return;
			do
			{
				if (c == '{')
				{
					String(text);
					if (!Take(':'))
						bad = true;
				}
				if (!bad)
					Skip(depth + 1);
			}
			while (!bad && Take(','));
			if (!bad && !Take(end))
				bad = true;
		}
		else
		{
			const char* from = p;
			while (*p != 0 && strchr(",]} \t\r\n", *p) == nil)
				p++;
			if (p == from)
				bad = true;
		}
	}
	// the members of an object: their names in turn, the value next
	bool Member(bool* first, char* name)
	{
		if (bad || Take('}'))
			return false;
		if (!*first && !Take(','))
			bad = true;
		*first = false;
		UniChar text[kMaxText];
		String(text);
		if (bad || !Take(':'))
		{
			bad = true;
			return false;
		}
		long i = 0;
		for (; text[i] != 0 && i < 31; i++)
			name[i] = (char) text[i];
		name[i] = 0;
		return true;
	}
};


static bool
IsWordMark(UniChar c)
{
	return c != 0 && (c < 0x80 ? strchr(".,;:!?'\")]}", (char) c) != nil
							   : c == 0x2019 || c == 0x201D || c == 0x2026);
}


// a reading added, unless it has a space in it, a character the Newton
// has none for, or is there already
static void
AddReading(WordReaderAnswer* answer, const UniChar* word, const UniChar* marks)
{
	if (answer->fCount >= kWordReaderMaxWords)
		return;
	UniChar text[kWordReaderMaxLength];
	long n = 0;
	for (int part = 0; part < 2; part++)
		for (const UniChar* s = part == 0 ? word : marks; *s != 0; s++)
		{
			if (*s <= ' ' || *s == 0xA0 || *s == 0xFFFD || n >= kWordReaderMaxLength - 1)
				return;
			// (quotes straight, as Rosetta's are)
			text[n++] = *s == 0x2018 || *s == 0x2019 ? '\'' : *s == 0x201C || *s == 0x201D ? '"' : *s;
		}
	text[n] = 0;
	if (n == 0)
		return;
	char* out = answer->fWords[answer->fCount];
	ConvertFromUnicode(text, out, kMacRomanEncoding, kWordReaderMaxLength - 1);
	out[n] = 0;
	// (there and back: what Mac Roman does not have comes back changed)
	UniChar back[kWordReaderMaxLength];
	ConvertToUnicode(out, back, kMacRomanEncoding, n);
	if (memcmp(back, text, (size_t) n * sizeof(UniChar)) != 0)
		return;
	for (long i = 0; i < answer->fCount; i++)
		if (strcmp(answer->fWords[i], out) == 0)
			return;
	answer->fCount++;
}


bool
ParseMyScriptWord(const char* json, WordReaderAnswer* answer)
{
	answer->fCount = 0;
	JSONWalk walk = { json, false };
	char name[32];
	UniChar label[kMaxText] = { 0 };
	UniChar candidates[kWordReaderMaxWords][kMaxText];
	UniChar marks[kMaxText] = { 0 };			// what follows the first word
	long candidateCount = 0, wordCount = 0;
	bool onlyMarks = true;

	if (!walk.Take('{'))
		return false;
	for (bool first = true; walk.Member(&first, name); )
	{
		if (strcmp(name, "result") != 0 || !walk.Take('{'))
		{
			walk.Skip();
			continue;
		}
		for (bool firstIn = true; walk.Member(&firstIn, name); )
		{
			if (strcmp(name, "label") == 0 && walk.Peek() == '"')
				walk.String(label);
			else if (strcmp(name, "words") == 0 && walk.Take('['))
			{
				if (walk.Take(']'))
					continue;
				do
				{
					UniChar word[kMaxText] = { 0 };
					if (!walk.Take('{'))
					{
						walk.bad = true;
						break;
					}
					for (bool firstOf = true; walk.Member(&firstOf, name); )
					{
						if (strcmp(name, "label") == 0 && walk.Peek() == '"')
							walk.String(word);
						else if (strcmp(name, "candidates") == 0 && wordCount == 0 && walk.Take('['))
						{
							if (walk.Take(']'))
								continue;
							do
							{
								UniChar text[kMaxText];
								walk.String(text);
								if (candidateCount < kWordReaderMaxWords)
									memcpy(candidates[candidateCount++], text, sizeof(text));
							}
							while (!walk.bad && walk.Take(','));
							if (!walk.Take(']'))
								walk.bad = true;
						}
						else
							walk.Skip();
					}
					if (wordCount++ > 0)
					{
						long n = Ustrlen(marks);
						for (long i = 0; word[i] != 0; i++)
						{
							onlyMarks = onlyMarks && IsWordMark(word[i]);
							if (n < kMaxText - 1)
								marks[n++] = word[i];
						}
						marks[n] = 0;
					}
				}
				while (!walk.bad && walk.Take(','));
				if (!walk.Take(']'))
					walk.bad = true;
			}
			else
				walk.Skip();
		}
	}
	if (walk.bad)
		return false;

	const UniChar none[1] = { 0 };
	AddReading(answer, label, none);
	if (answer->fCount == 0)
		return false;
	if (onlyMarks)
		for (long i = 0; i < candidateCount; i++)
			AddReading(answer, candidates[i], marks);
	return true;
}
