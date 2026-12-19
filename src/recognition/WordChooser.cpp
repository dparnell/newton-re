/*
	File:		recognition/WordChooser.cpp

	Contains:	HOST ONLY: a better choice among Rosetta's guesses -
				WordChooser.h.  The rules and the weights are those of the
				experiment in docs/recognition/word-chooser.md.
*/

#include "WordChooser.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// What one step of a thing is worth, in hundredths of Rosetta's score
const double	kLanguageWeight		= 0.15;		// a natural logarithm of the word's chance
const double	kRepairCost			= 150;		// one slip, in Rosetta's scores
const double	kBackOff			= 5;		// how soon a pair's count is believed
const double	kOddChance			= 1e-6;		// what is no word
const double	kMixedPenalty		= 5;		// and has letters and digits in it
const double	kNumberShare		= 30;		// "<n>" stands for every number
const long		kKnownWithin		= 60;		// a listed word this near the best: nothing to repair
const unsigned	kInkScore			= 900;		// left as ink (WordReader.h)
const double	kMostSlips			= 1.5;
const double	kShortWordCount		= 20000;	// what a repair of a short word must be met
const long		kMaxWord			= 72;
const long		kMaxGuesses			= 16;
const long		kRepairedGuesses	= 5;

enum { kNone = -1, kMixed = -2 };	// in place of a word's number: no word; letters and digits

static uint8_t*			gFile = nullptr;
static const char**		gWords = nullptr;		// sorted
static const uint8_t*	gListed;				// on the Newton's lists
static const uint8_t*	gCounts;
static uint32_t*		gPairStarts = nullptr;
static const uint8_t*	gPairs;
static uint32_t*		gByLength = nullptr;	// the listed words, shorter ones first
static uint32_t			gLengthStarts[kMaxWord + 1];
static long				gWordCount = 0;
static double			gTotal;
static long				gStart = kNone, gNumber = kNone;
static bool				gUsing = false;
static long				gBefore = kNone;		// the word before


static uint32_t
Long(const uint8_t* p)
{
	return (uint32_t) p[0] << 24 | (uint32_t) p[1] << 16 | (uint32_t) p[2] << 8 | p[3];
}


static double
Count(uint8_t n)
{
	return n == 0 ? 0 : exp2((n - 1) / 10.0);
}


static long
FindWord(const char* word)
{
	long from = 0, to = gWordCount;
	while (from < to)
	{
		long middle = (from + to) / 2;
		int order = strcmp(gWords[middle], word);
		if (order == 0)
			return middle;
		if (order < 0)
			from = middle + 1;
		else
			to = middle;
	}
	return kNone;
}


// Letters that look alike written
static bool	gAlike[128][128];

static void
SetAlike(void)
{
	static const char kPairs[] = "rnrvnuuvuooaaogqgygzqyyzceeoaonmilltitijhkhnbhclftsgvwwukhrses";
	for (const unsigned char* p = (const unsigned char*) kPairs; *p != 0; p += 2)
		gAlike[p[0]][p[1]] = gAlike[p[1]][p[0]] = true;
}


// The file's parts pointed at; false when they do not add up
static bool
TakeApart(const uint8_t* p, size_t size)
{
	if (size < 24 || memcmp(p, "NWCH", 4) != 0 || Long(p + 4) != 1)
		return false;
	size_t words = Long(p + 8), pairs = Long(p + 12), strings = Long(p + 20);
	if (words == 0 || words > 0xffffff || pairs > 0xffffff || strings > size
	 || size != 24 + strings + 4 * words + 4 * pairs || p[24 + strings - 1] != 0)
		return false;
	gTotal = Long(p + 16);
	gWords = (const char**) malloc(words * sizeof(char*));
	gPairStarts = (uint32_t*) malloc((words + 1) * sizeof(uint32_t));
	gByLength = (uint32_t*) malloc(words * sizeof(uint32_t));
	if (gWords == nullptr || gPairStarts == nullptr || gByLength == nullptr)
		return false;
	const char* s = (const char*) p + 24;
	const char* end = s + strings;
	for (size_t i = 0; i < words; i++, s += strlen(s) + 1)
	{
		if (s >= end || strlen(s) >= (size_t) kMaxWord)
			return false;
		gWords[i] = s;
	}
	gListed = p + 24 + strings;
	gCounts = gListed + words;
	const uint8_t* starts = gCounts + words;
	gPairs = starts + 2 * words;
	uint32_t at = 0;
	for (size_t i = 0; i < words; i++)
	{
		gPairStarts[i] = at;
		at += starts[2 * i] << 8 | starts[2 * i + 1];
	}
	gPairStarts[words] = at;
	if (at != pairs)
		return false;
	gWordCount = (long) words;
	uint32_t next[kMaxWord + 1] = {};
	for (size_t i = 0; i < words; i++)
		if (gListed[i])
			next[strlen(gWords[i])]++;
	uint32_t n = 0;
	for (long length = 0; length <= kMaxWord; length++)
	{
		gLengthStarts[length] = n;
		n += next[length];
		next[length] = gLengthStarts[length];
	}
	for (size_t i = 0; i < words; i++)
		if (gListed[i])
			gByLength[next[strlen(gWords[i])]++] = (uint32_t) i;
	SetAlike();
	gStart = FindWord("<s>");
	gNumber = FindWord("<n>");
	gBefore = gStart;
	return true;
}


bool
LoadWordChooser(const char* path)
{
	free(gFile); free(gWords); free(gPairStarts); free(gByLength);
	gFile = nullptr; gWords = nullptr; gPairStarts = nullptr; gByLength = nullptr;
	gWordCount = 0;
	FILE* f = path != nullptr ? fopen(path, "rb") : nullptr;
	if (f == nullptr)
		return false;
	long size = fseek(f, 0, SEEK_END) == 0 ? ftell(f) : -1;
	rewind(f);
	if (size > 0 && (gFile = (uint8_t*) malloc((size_t) size)) != nullptr
	 && fread(gFile, 1, (size_t) size, f) == (size_t) size && TakeApart(gFile, (size_t) size))
	{
		fclose(f);
		return true;
	}
	fclose(f);
	gWordCount = 0;
	return false;
}


bool	HaveWordChooser(void)		{ return gWordCount > 0; }
void	UseWordChooser(bool on)		{ gUsing = on; gBefore = gStart; }
bool	UsingWordChooser(void)		{ return gUsing && gWordCount > 0; }
void	ForgetWordBefore(void)		{ gBefore = gStart; }

const char*
WordBefore(void)
{
	return gBefore >= 0 ? gWords[gBefore] : "";
}


static bool	IsLetter(char c)	{ return c >= 'a' && c <= 'z'; }
static bool	IsDigit(char c)		{ return c >= '0' && c <= '9'; }
static char	Lower(char c)		{ return c >= 'A' && c <= 'Z' ? (char) (c + 'a' - 'A') : c; }


// What a guess is to the counts: `word` is it in small letters without the
// marks around it, when it is written as a word is (kNone back with `word`
// filled: a word they do not have)
static long
KeyOf(const char* guess, char* word)
{
	static const char kMarks[] = ".,?!;:\"()";
	word[0] = 0;
	size_t n = strlen(guess);
	while (n > 0 && strchr(kMarks, *guess) != nullptr)
		guess++, n--;
	while (n > 0 && strchr(kMarks, guess[n - 1]) != nullptr)
		n--;
	if (n == 0 || n >= (size_t) kMaxWord)
		return kNone;
	long letters = 0, digits = 0, marks = 0, points = 0;
	for (size_t i = 0; i < n; i++)
	{
		char c = Lower(guess[i]);
		word[i] = c;
		if (IsLetter(c))
			letters++;
		else if (IsDigit(c))
			digits++;
		else if (c == '\'' && marks == 0 && i > 0 && i + 1 < n)
			marks++;
		else if ((c == '.' || c == ',') && i > 0 && i + 1 < n && IsDigit(guess[i - 1]) && IsDigit(guess[i + 1]))
			points++;
		else
			marks = 2;
	}
	word[n] = 0;
	if (digits > 0 && digits + points == (long) n)
		return gNumber;
	if (letters > 0 && letters + marks == (long) n && marks < 2)
		return FindWord(word);
	word[0] = 0;
	return letters > 0 && digits > 0 ? kMixed : kNone;
}


// The natural logarithm of the chance of the word after the one before,
// falling back on how common it is
static double
Chance(long key, const char* word)
{
	if (word[0] == 0 && key != gNumber)
		return log(kOddChance) - (key == kMixed ? kMixedPenalty : 0);
	bool listed = key >= 0 && (gListed[key] || key == gNumber);
	double alone = ((key >= 0 ? Count(gCounts[key]) : 0) + (listed ? 0.5 : 0.02)) / gTotal;
	double before = gBefore >= 0 ? Count(gCounts[gBefore]) : 0;
	double chance = alone;
	if (before > 0)
	{
		double both = 0;
		uint32_t from = gPairStarts[gBefore], to = gPairStarts[gBefore + 1];
		while (key >= 0 && from < to)
		{
			uint32_t middle = (from + to) / 2;
			uint32_t pair = Long(gPairs + 4 * middle);
			if ((long) (pair >> 8) == key)
			{
				both = Count((uint8_t) pair);
				break;
			}
			if ((long) (pair >> 8) < key)
				from = middle + 1;
			else
				to = middle;
		}
		chance = (both + kBackOff * alone) / (before + kBackOff);
	}
	return log(chance) - (key == gNumber ? log(kNumberShare) : 0);
}


static inline bool	Alike(char a, char b)	{ return gAlike[(unsigned char) a & 127][(unsigned char) b & 127]; }
static inline double Other(char a, char b)	{ return a == b ? 0 : Alike(a, b) ? 0.5 : 1; }


// How many slips make `a` of `b`, whose lengths differ by one at most; 99
// when more than `most`, which is under two: so there is one letter more or
// less at most, and none when they are as long.  (Every listed word of about the
// length is asked about, 30,000 of them, so it gives up as soon as it can.)
static double
Slips(const char* a, long na, const char* b, long nb, double most)
{
	if (na == nb)
	{
		double slips = 0;
		for (long i = 0; i < na && slips <= most; i++)
			slips += Other(a[i], b[i]);
		return slips <= most ? slips : 99;
	}
	if (most < 1)
		return 99;
	const char* more = na > nb ? a : b;		// the one with a letter more
	const char* less = na > nb ? b : a;
	long n = na > nb ? nb : na;
	// the rest of it, from the end: what the letters after the odd one differ by
	double after = 0;
	for (long i = 0; i < n; i++)
		after += Other(more[i + 1], less[i]);
	double best = after, before = 0;
	for (long i = 0; i < n && before + 1 <= most; i++)
	{
		before += Other(more[i], less[i]);
		after -= Other(more[i + 1], less[i]);
		if (before + after < best)
			best = before + after;
	}
	return best + 1 <= most ? best + 1 : 99;
}


// A word not to be repaired: on the lists, and met in English (one of two
// letters often: "io", "la")
static bool
Known(long key)
{
	if (key < 0 || !gListed[key])
		return false;
	return Count(gCounts[key]) >= (strlen(gWords[key]) > 2 ? 2.9 : 290);
}


// The guess as letters: what is the same stroke as an l is one
static long
Letters(const char* guess, char* out)
{
	long n = 0;
	for (; *guess != 0 && n < kMaxWord - 2; guess++)
	{
		char c = *guess;
		c = strchr("1|!I", c) != nullptr ? 'l' : c == '0' ? 'o' : c == '$' ? 's' : c == '+' ? 't' : Lower(c);
		if (IsLetter(c) || c == '\'')
			out[n++] = c;
	}
	out[n] = 0;
	return n;
}


bool
ChooseWord(char** words, const unsigned short* scores, long count, char* out, size_t room)
{
	out[0] = 0;
	if (!HaveWordChooser() || count < 1)
		return false;
	if (count > kMaxGuesses)
		count = kMaxGuesses;
	char first[kMaxWord];
	long firstKey = KeyOf(words[0], first);
	long chosen = 0, repaired = kNone;
	long key = firstKey;

	if (scores[0] < kInkScore)
	{
		long keys[kMaxGuesses];
		double best = 0;
		bool known = firstKey == gNumber;
		for (long i = 0; i < count; i++)
		{
			char word[kMaxWord];
			keys[i] = KeyOf(words[i], word);
			double value = scores[i] / 100.0 - kLanguageWeight * Chance(keys[i], word);
			if (i == 0 || value < best)
			{
				best = value;
				chosen = i;
			}
			known = known || (scores[i] <= scores[0] + kKnownWithin && Known(keys[i]));
		}
		key = keys[chosen];
		for (long i = 0; !known && i < count && i < kRepairedGuesses; i++)
		{
			char letters[kMaxWord];
			long n = Letters(words[i], letters);
			if (n < 2)
				continue;
			bool small = n < 4;
			uint32_t to = gLengthStarts[small ? n + 1 : n + 2];
			for (uint32_t w = gLengthStarts[small ? n : n - 1]; w < to; w++)
			{
				long candidate = (long) gByLength[w];
				const char* word = gWords[candidate];
				if (small)
				{
					// a short word: only a very common one, shape for shape
					bool alike = Count(gCounts[candidate]) >= kShortWordCount;
					for (long j = 0; alike && j < n; j++)
						alike = letters[j] == word[j] || Alike(letters[j], word[j]);
					if (!alike)
						continue;
				}
				double slips = Slips(letters, n, word, (long) strlen(word), small ? 1 : kMostSlips);
				if (slips > kMostSlips)
					continue;
				bool said = false;
				for (long j = 0; j < count; j++)
					said = said || keys[j] == candidate;
				if (said)
					continue;
				double value = (scores[i] + kRepairCost * slips) / 100 - kLanguageWeight * Chance(candidate, word);
				if (value < best)
				{
					best = value;
					key = repaired = candidate;
				}
			}
		}
	}

	size_t length = strlen(words[0]);
	char mark = length > 1 && strchr(".,?!;:", words[0][length - 1]) != nullptr ? words[0][length - 1] : 0;
	if (repaired != kNone)
	{
		// spelt as the list has it, with the first guess's capital and end mark
		snprintf(out, room, "%s", gWords[repaired]);
		if (strlen(out) >= 4 && words[0][0] >= 'A' && words[0][0] <= 'Z')
			out[0] = (char) (out[0] - 'a' + 'A');
		size_t n = strlen(out);
		if (mark != 0 && n + 1 < room)
		{
			out[n] = mark;
			out[n + 1] = 0;
		}
	}
	else
		snprintf(out, room, "%s", words[chosen]);

	length = strlen(out);
	gBefore = key < 0 ? kNone : length > 0 && strchr(".?!", out[length - 1]) != nullptr ? gStart : key;
	return repaired != kNone || chosen != 0;
}
