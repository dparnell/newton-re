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
#if NEWTON_INKREADER
#include "small/SmallReader.h"		// (WholeWord)
#endif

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
// ... and with another reader's readings (docs/recognition/ink-reader.md)
const double	kOursWeight			= 0.2;		// a natural logarithm under its best reading
const double	kNotOurs			= 8;		// how far under it a word it does not have is, and the most any is
const double	kSureFrom			= -2;		// ... a word it does not have is further under the surer it is of
const double	kSureMost			= 4;		//     its best one: by its chance above this, and at most so much
const double	kNotRosettas		= 150;		// over Rosetta's best, what a word only the other has scores

// ... and with the word after (docs/recognition/word-chooser.md, "Second thoughts")
const long		kKept				= 12;		// of a word's readings
const double	kMostSentence		= 2.5;		// what a neighbour can change a reading's value by, about

enum { kNone = -1, kMixed = -2, kGarbled = -3 };	// in place of a word's number: no word; letters and digits; IsGarbled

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

// A reading kept until the next word is there
struct Kept
{
	double	fBase;					// what it is worth without the word before ...
	double	fValue;					// ... and with it: the lower the better
	long	fKey;
	bool	fWord;					// written as a word is
	char	fText[kMaxWord + 2];
};
static bool				gSecond = false;
static Kept*			gNow = nullptr;					// this word's, the best first (4 KB with the next two, made when switched on: the
														// T-Deck's internal memory has none to spare)
static Kept*			gThen = nullptr;				// the one before's, the one written first
static long				gNowCount = 0, gThenCount = 0;
static bool				gRevised = false;
// Those waiting for the next word to be written: words are read several at a
// time, before the first of them is on the page
struct Waiting { char fWas[kMaxWord + 2], fNow[kMaxWord + 2], fWord[kMaxWord + 2]; };
const long				kWaiting = 8;
static Waiting*			gWaiting = nullptr;
static long				gWaitingCount = 0;
static char				gWas[kMaxWord + 2], gIs[kMaxWord + 2];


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
void	UseWordChooser(bool on)		{ gUsing = on; ForgetWordBefore(); }
bool	UsingWordChooser(void)		{ return gUsing && gWordCount > 0; }
void	ForgetWordBefore(void)		{ gBefore = gStart; gThenCount = 0; gRevised = false; }

const char*
WordBefore(void)
{
	return gBefore >= 0 ? gWords[gBefore] : "";
}


static bool	IsLetter(char c)	{ return c >= 'a' && c <= 'z'; }
static bool	IsDigit(char c)		{ return c >= '0' && c <= '9'; }
static char	Lower(char c)		{ return c >= 'A' && c <= 'Z' ? (char) (c + 'a' - 'A') : c; }


#if NEWTON_INKREADER
// What the ink reader's project knows of Rosetta's mistakes and its own
// (docs/recognition/ink-reader.md): one copy, for its package and for newton
namespace InkRules
{
struct Lists {};
static bool
Listed(const Lists*, const char* text);
#include "package/rules.inc"
}
#endif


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
#if NEWTON_INKREADER
	if (InkRules::IsDecade(guess))
		return gNumber;						// ("1950s")
#endif
	return letters > 0 && digits > 0 ? kMixed : kNone;
}


// Letters with a mark or an accent among them that no English word has ("/eHace",
// "cmnersah" with an accent): as unlikely as letters that are no word.  Only with another
// reader's readings: Rosetta's alone may have nothing better.
static bool
IsGarbled(const char* guess)
{
	bool letters = false, odd = false;
	for (; *guess != 0; guess++)
	{
		if (IsDigit(*guess))
			return false;
		letters = letters || IsLetter(Lower(*guess));
		odd = odd || (unsigned char) *guess >= 128 || strchr("/*<>{}[]|~_+=\\^#%$!`", *guess) != nullptr;
	}
	return letters && odd;
}


// The natural logarithm of the chance of the word after `prior`, falling
// back on how common it is; `isWord`: it is written as a word is
static double
ChanceAfter(long prior, long key, bool isWord)
{
	if (key == kGarbled)
		return log(0.02 / gTotal);
	if (!isWord && key != gNumber)
		return log(kOddChance) - (key == kMixed ? kMixedPenalty : 0);
	bool listed = key >= 0 && (gListed[key] || key == gNumber);
	double alone = ((key >= 0 ? Count(gCounts[key]) : 0) + (listed ? 0.5 : 0.02)) / gTotal;
	double before = prior >= 0 ? Count(gCounts[prior]) : 0;
	double chance = alone;
	if (before > 0)
	{
		double both = 0;
		uint32_t from = gPairStarts[prior], to = gPairStarts[prior + 1];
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

static double	Chance(long key, const char* word)	{ return ChanceAfter(gBefore, key, word[0] != 0); }


// What a word written is for the next one: its number, or a sentence's start
static long
Context(long key, const char* text)
{
	size_t n = strlen(text);
	return key < 0 ? (long) kNone : n > 0 && strchr(".?!", text[n - 1]) != nullptr ? gStart : key;
}


// A reading of this word kept, if it is one of the best
static void
Keep(double value, double chance, long key, bool isWord, const char* text)
{
	if (!gSecond || strlen(text) >= sizeof(gNow[0].fText))
		return;
	long at = gNowCount;
	while (at > 0 && value < gNow[at - 1].fValue)
		at--;
	if (at >= kKept)
		return;
	if (gNowCount < kKept)
		gNowCount++;
	memmove(gNow + at + 1, gNow + at, (size_t) (gNowCount - 1 - at) * sizeof(Kept));
	gNow[at].fBase = value + kLanguageWeight * chance;
	gNow[at].fValue = value;
	gNow[at].fKey = key;
	gNow[at].fWord = isWord;
	strcpy(gNow[at].fText, text);
}


static bool	SameWord(const char* a, const char* b);

// The word before and this one chosen together: whether another reading of
// that one is best, this one's values then being those after it.  Only a word
// met in English, and more than other marks or capitals: nothing is known of what follows
// a word that is none, and "cqptai7" would take the place of "captain".
static bool
Reconsider(void)
{
	long best = 0;
	double least = 0;
	for (long i = 0; i < gThenCount; i++)
	{
		if (i > 0 && (gThen[i].fKey < 0 || gThen[i].fKey == gNumber || SameWord(gThen[i].fText, gThen[0].fText)))
			continue;
		long prior = Context(gThen[i].fKey, gThen[i].fText);
		double after = 0;
		for (long j = 0; j < gNowCount; j++)
		{
			double value = gNow[j].fBase - kLanguageWeight * ChanceAfter(prior, gNow[j].fKey, gNow[j].fWord);
			if (j == 0 || value < after)
				after = value;
		}
		if (i == 0 || gThen[i].fValue + after < least - 1e-9)
		{
			least = gThen[i].fValue + after;
			best = i;
		}
	}
	if (best == 0)
		return false;
	strcpy(gWas, gThen[0].fText);
	strcpy(gIs, gThen[best].fText);
	gBefore = Context(gThen[best].fKey, gThen[best].fText);
	for (long j = 0; j < gNowCount; j++)
		gNow[j].fValue = gNow[j].fBase - kLanguageWeight * ChanceAfter(gBefore, gNow[j].fKey, gNow[j].fWord);
	return true;
}


void
UseSecondThoughts(bool on)
{
	if (on && gNow == nullptr)
	{
		gNow = (Kept*) malloc(2 * kKept * sizeof(Kept) + kWaiting * sizeof(Waiting));
		gThen = gNow + kKept;
		gWaiting = (Waiting*) (gThen + kKept);
	}
	gSecond = on && gNow != nullptr;
	gNowCount = gThenCount = gWaitingCount = 0;
	gRevised = false;
}

bool	UsingSecondThoughts(void)		{ return gSecond && gWordCount > 0; }

bool
SecondThought(const char** was, const char** now)
{
	*was = gWas;
	*now = gIs;
	return gRevised;
}


// The same but for the first letter's capital, which the page may have put there
static bool
AsWritten(const char* a, const char* b)
{
	return Lower(*a) == Lower(*b) && (*a == 0 || strcmp(a + 1, b + 1) == 0);
}


void
RememberSecondThought(const char* was, const char* now, const char* word)
{
	if (!gSecond)
		return;
	if (gWaitingCount == kWaiting)
		memmove(gWaiting, gWaiting + 1, (size_t) --gWaitingCount * sizeof(Waiting));
	Waiting* w = &gWaiting[gWaitingCount++];
	snprintf(w->fWas, sizeof(w->fWas), "%s", was);
	snprintf(w->fNow, sizeof(w->fNow), "%s", now);
	snprintf(w->fWord, sizeof(w->fWord), "%s", word);
}


bool
TakeSecondThought(const char* before, const char* word, char* now, size_t room)
{
	for (long i = 0; i < gWaitingCount; i++)
		if (AsWritten(gWaiting[i].fWord, word))
		{
			bool same = AsWritten(gWaiting[i].fWas, before);
			snprintf(now, room, "%s", gWaiting[i].fNow);
			if (before[0] != gWaiting[i].fWas[0] && now[0] >= 'a' && now[0] <= 'z')
				now[0] = (char) (now[0] - 'a' + 'A');
			// done with, whether or not it is still to be put right, and
			// so are those before it, whose words went elsewhere
			gWaitingCount -= i + 1;
			memmove(gWaiting, gWaiting + i + 1, (size_t) gWaitingCount * sizeof(Waiting));
			return same;
		}
	return false;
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


static bool
IsWordChar(char c)
{
	return IsLetter(Lower(c)) || IsDigit(c) || c == '_' || (unsigned char) c >= 128;
}


// Whether two readings are the same but for capitals and the marks in and around them
static bool
SameWord(const char* a, const char* b)
{
	const char* wholeA = a;
	const char* wholeB = b;
	bool some = false;
	for (;; a++, b++)
	{
		while (*a != 0 && !IsWordChar(*a))
			a++;
		while (*b != 0 && !IsWordChar(*b))
			b++;
		if (Lower(*a) != Lower(*b))
			return false;
		if (*a == 0)
			return some || strcmp(wholeA, wholeB) == 0;		// (marks alone: the same marks)
		some = true;
	}
}


#if NEWTON_INKREADER
namespace InkRules
{
static bool
Listed(const Lists*, const char* text)
{
	char word[kMaxWord];
	return Known(KeyOf(text, word)) || IsDecade(text);
}


// The reading when these rules alone settle it, or nil.  `cut`: the words the
// strokes are, if several; `room` holds kNumberRoom
static const char*
Settled(char** words, const unsigned short* scores, long count, bool letters,
		const char* const* ours, const float* chances, long ourCount, const char* cut, char* room)
{
	Lists lists;
	const char* number = Number(&lists, words, scores, count, room);
	if (number == nullptr && letters && Sure(&lists, words, scores, count))
	{
		number = Degrees(words, scores, count);
		if (number == nullptr)
			number = words[0];
	}
	if (number != nullptr || ourCount < 1)
		return number;
	if (cut != nullptr && cut[0] != 0 && !Listed(&lists, words[0]))
		return cut;
	if (letters)
		return nullptr;
	WholeWord best;
	snprintf(best.fText, sizeof(best.fText), "%s", ours[0]);
	best.fScore = (int32_t) (fmax(fmin(chances[0], 30000), -30000) * 65536);
	return IsWordAfterAll(&best, 1, scores[0]) || IsDecadeAfterAll(words[0], &best, 1)
		|| IsIAfterAll(words[0], &best, 1) ? ours[0] : nullptr;
}
}
#endif


// How far under the other reader's best reading the word is
static double
FarFromOurs(const char* word, const char* const* ours, const float* chances, long ourCount)
{
	if (ourCount < 1)
		return 0;
	double sure = chances[0] - kSureFrom;
	double far = kNotOurs + (sure < 0 ? 0 : sure > kSureMost ? kSureMost : sure);
	for (long i = 0; i < ourCount; i++)
		if (chances[0] - chances[i] < far && SameWord(word, ours[i]))
			far = chances[0] - chances[i];
	return far;
}


// A word of the lists spelt as it is written: with the first guess's capital and end mark
static void
SpellAs(const char* guess, const char* word, char* out, size_t room)
{
	size_t length = strlen(guess);
	snprintf(out, room, "%s", word);
	if (strlen(out) >= 4 && guess[0] >= 'A' && guess[0] <= 'Z')
		out[0] = (char) (out[0] - 'a' + 'A');
	size_t n = strlen(out);
	if (length > 1 && strchr(".,?!;:", guess[length - 1]) != nullptr && n + 1 < room)
	{
		out[n] = guess[length - 1];
		out[n + 1] = 0;
	}
}


bool
ChooseWord(char** words, const unsigned short* scores, long count, char* out, size_t room,
		   const char* const* ours, const float* chances, long ourCount, const char* cut)
{
	out[0] = 0;
	gRevised = false;
	gNowCount = 0;
	if (!HaveWordChooser() || count < 1)
		return false;
	if (count > kMaxGuesses)
		count = kMaxGuesses;
	if (ourCount > kMaxGuesses)
		ourCount = kMaxGuesses;
	bool letters = false;
	for (const char* p = words[0]; *p != 0; p++)
		letters = letters || (IsWordChar(*p) && !IsDigit(*p) && *p != '_');
#if NEWTON_INKREADER
	char number[InkRules::kNumberRoom];
	const char* settled = ours != nullptr && scores[0] < kInkScore
						? InkRules::Settled(words, scores, count, letters, ours, chances, ourCount, cut, number) : nullptr;
#else
	(void) cut;
#endif
	if (!letters)
		ourCount = 0;
	char first[kMaxWord];
	long firstKey = KeyOf(words[0], first);
	long chosen = 0, repaired = kNone, chosenOurs = kNone;
	long key = firstKey;

	if (scores[0] < kInkScore && (letters || ours == nullptr))
	{
		long keys[2 * kMaxGuesses];
		double best = 0;
		bool known = firstKey == gNumber;
		for (long i = 0; i < count; i++)
		{
			char word[kMaxWord];
			keys[i] = KeyOf(words[i], word);
			if (ourCount > 0 && keys[i] == kNone && word[0] == 0 && IsGarbled(words[i]))
				keys[i] = kGarbled;
			double chance = Chance(keys[i], word);
			double value = scores[i] / 100.0 - kLanguageWeight * chance
						 + kOursWeight * FarFromOurs(words[i], ours, chances, ourCount);
			Keep(value, chance, keys[i], word[0] != 0, words[i]);
			if (i == 0 || value < best)
			{
				best = value;
				chosen = i;
			}
			known = known || (scores[i] <= scores[0] + kKnownWithin && Known(keys[i]));
		}
		key = keys[chosen];
		long allKeys = count;
		for (long i = 0; i < ourCount; i++)
		{
			bool said = false;
			for (long j = 0; j < count; j++)
				said = said || SameWord(words[j], ours[i]);
			char word[kMaxWord];
			long ourKey = KeyOf(ours[i], word);
			for (long j = 0; word[0] == 0 && j < i; j++)
				said = said || SameWord(ours[j], ours[i]);		// (its better reading with a stray mark, "tomorrow'")
			if (said)
				continue;
			keys[allKeys++] = ourKey;
			double chance = Chance(ourKey, word);
			double value = (scores[0] + kNotRosettas) / 100 - kLanguageWeight * chance
						 + kOursWeight * FarFromOurs(ours[i], ours, chances, ourCount);
			Keep(value, chance, ourKey, word[0] != 0, ours[i]);
			if (value < best)
			{
				best = value;
				chosenOurs = i;
				key = ourKey;
			}
		}
		for (long i = 0; !known && i < count && i < kRepairedGuesses; i++)
		{
			char spelt[kMaxWord];
			long n = Letters(words[i], spelt);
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
						alike = spelt[j] == word[j] || Alike(spelt[j], word[j]);
					if (!alike)
						continue;
				}
				double slips = Slips(spelt, n, word, (long) strlen(word), small ? 1 : kMostSlips);
				if (slips > kMostSlips)
					continue;
				bool said = false;
				for (long j = 0; j < allKeys; j++)
					said = said || keys[j] == candidate;
				if (said)
					continue;
				double chance = Chance(candidate, word);
				double value = (scores[i] + kRepairCost * slips) / 100 - kLanguageWeight * chance;
				if (value >= best + (gSecond ? kMostSentence : 0))
					continue;
				value += kOursWeight * FarFromOurs(word, ours, chances, ourCount);
				bool kept = false;				// (a slip from another guess too: the nearer)
				for (long j = 0; j < gNowCount; j++)
					kept = kept || (gNow[j].fKey == candidate && gNow[j].fValue <= value);
				if (gSecond && !kept)
				{
					char spelling[kMaxWord + 2];
					SpellAs(words[0], word, spelling, sizeof(spelling));
					Keep(value, chance, candidate, true, spelling);
				}
				if (value < best)
				{
					best = value;
					key = repaired = candidate;
				}
			}
		}
	}

	if (repaired != kNone)
		SpellAs(words[0], gWords[repaired], out, room);
	else
		snprintf(out, room, "%s", chosenOurs != kNone ? ours[chosenOurs] : words[chosen]);

#if NEWTON_INKREADER
	if (settled == nullptr && ours != nullptr && InkRules::Decade(out, number))
		settled = number;							// ("SOs" is no word)
	if (settled != nullptr)
	{
		char word[kMaxWord];
		snprintf(out, room, "%s", settled);
		key = KeyOf(out, word);
	}
#endif

	if (gSecond)
	{
		if (gNowCount == 0 || strcmp(gNow[0].fText, out) != 0)
		{
			gNowCount = 0;						// left as it is
			Keep(0, 0, key, false, out);
		}
		gRevised = gThenCount > 0 && gNowCount > 0 && Reconsider();
		long best = 0;
		for (long i = 1; gRevised && i < gNowCount; i++)
			if (gNow[i].fValue < gNow[best].fValue)
				best = i;
		gThenCount = gNowCount;
		memcpy(gThen, gNow, (size_t) gNowCount * sizeof(Kept));
		if (gRevised)
		{
			gThen[0] = gNow[best];				// the one written first
			gThen[best] = gNow[0];
			key = gNow[best].fKey;
			snprintf(out, room, "%s", gNow[best].fText);
		}
	}
	gBefore = Context(key, out);
	return strcmp(out, words[0]) != 0;
}
