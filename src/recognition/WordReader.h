/*
	File:		recognition/WordReader.h

	Contains:	HOST ONLY: a second opinion on each word Rosetta reads, from
				an engine the machine newton runs on has (the Boox's
				MyScript service: host/android/HostBooxReader.cpp).

				Rosetta stays the recogniser: it groups the strokes into
				words and reads them as it always does.  When it hands a
				word up (`RosRecCheckWords`) and the writer has the reader
				on, the word's strokes are shown to the reader too, and its
				readings are put before Rosetta's, whose own then follow as
				alternatives.  Rosetta's stand alone when

				  - the reader has no answer in time, or is not there;
				  - the field takes no words (numbers, a phone number), or
					only some characters, or a letter at a time;
				  - Rosetta thinks the strokes are not writing at all (a
					score of 900 or worse, which is left as ink) and the
					reader has not read a word of two letters or more in
					them (ReaderWordRescues): an engine made to read
					answers something, a letter mostly, for many a drawing;
				  - the reading has a space in it: the strokes are one word.

				With "Rosetta + Ink" what Rosetta leaves as ink stays ink,
				unless "Read words left as ink" is on (hostRescueInk) and
				our reader is fairly sure of a longer word
				(ReaderWordRescuesSurely).

				The choice is the `hostWordReader` slot of the user
				configuration, a checkbox of the Handwriting Recognition slip
				(host/HostWordEngines.ns), off until it is set.

				With the recognisers' traces on (RecogTrace.h, "Log
				handwriting") each word's two readings are printed:
				  reader: 12345 ms: Boox read 3 strokes as "the" "The"; Rosetta "Me": Boox's taken, 118 ms

	DEVIATION: all of it.  No Newton headers: the host's side includes it.
*/

#ifndef __WORDREADER_H
#define __WORDREADER_H

struct WordReaderPoint
{
	float	fX, fY;			// in display pixels
	float	fMs;			// from the word's first point
};

const long	kWordReaderMaxWords		= 5;
const long	kWordReaderMaxLength	= 71;		// with its terminator: what Rosetta could have written
const long	kWordReaderInkScore		= 900;		// Rosetta's scores from here are left as ink (UnitConfidence)
const long	kWordReaderRescueScore	= 500;		// what a word gets that only the reader could read
const long	kWordReaderTimeout		= 700;		// milliseconds the writer is kept waiting, at most

struct WordReaderAnswer
{
	long	fCount;												// the best reading first
	char	fWords[kWordReaderMaxWords][kWordReaderMaxLength];	// Mac Roman
	float	fChances[kWordReaderMaxWords];						// their natural logarithms, from a reader that has them (SWordReader::fChances)
	char	fCut[kWordReaderMaxLength];							// the words, when the strokes read badly as one ("the gas"); else ""
};

enum
{
	kWordReaderWaiting,
	kWordReaderAnswered,
	kWordReaderNothing		// it has answered, and read no word
};

struct SWordReader
{
	const char*	fName;				// "Boox": in the traces
	const char*	fTitle;				// the checkbox's text, or its choice's in "Words read by"
	void		(*fUse)(bool on);	// turned on or off; nil for nothing to do
	// The word's strokes (`counts` of points each) sent to be read ==>
	// whether they were.  It does not wait for the answer: fAnswer says
	// whether that has come (kWordReaderWaiting until then), and fGiveUp
	// that nobody waits for it any more.  One word at a time.
	bool		(*fAsk)(const WordReaderPoint* points, const long* counts, long strokes);
	int			(*fAnswer)(WordReaderAnswer* answer);
	void		(*fGiveUp)(void);		// nil for nothing to do
	bool		fChances;				// its answers have their chances, for the word chooser
	// One that learns the writer's hand (nil for none).  The word last asked
	// about is kept as `key` (the time its first stroke began), while learning is
	// on; whether one is; and what a kept word says, the writer having left it or
	// put it right, which is learnt when there is time.
	void		(*fKeep)(unsigned long key);
	bool		(*fKept)(unsigned long key);
	void		(*fLearn)(unsigned long key, const char* text);		// Mac Roman
};

// Who reads the words: Rosetta, with or without another.  There may be two
// others, the machine's own engine (a Boox's) and the project's ink reader.
enum
{
	kWordsByRosetta,
	kWordsByBoth,			// chosen among Rosetta's readings and the ink reader's (WordChooser.h)
	kWordsByInkReader,		// the ink reader's first, then Rosetta's
	kWordsByHost			// the machine's first, then Rosetta's
};

void				SetHostWordReader(const SWordReader* reader);	// the machine's; nil for none
const SWordReader*	HostWordReader(void);
void				SetInkWordReader(const SWordReader* reader);	// the project's own
const SWordReader*	InkWordReader(void);
bool				CanReadWordsBy(long by);						// what that needs is there
void				UseWordsBy(long by);							// Rosetta until called, or where it cannot
long				WordsBy(void);
// With kWordsByBoth, whether strokes Rosetta leaves as ink are shown to the ink
// reader too (off until turned on; the others always are)
void				RescueInk(bool on);
bool				RescuingInk(void);
// For experiments: every reader there is shown each word and its readings
// are logged, whichever is used.  The writer waits for the slowest.
void				CompareWordReaders(bool on);
bool				ComparingWordReaders(void);

// Words are learnt from once this many more have been written: time to put one
// right, and no worse than at once (docs/recognition/ink-reader.md, "Learning a hand")
const long	kWordsBeforeLearning	= 10;

// What Rosetta's `words` become: the reader's first, then those of
// Rosetta's it has not said already.  `out` and `outScores` hold
// `room`.  ==> how many.  (Scores are the lower the better; the reader's
// get Rosetta's best, so they stay in order.)
long	MergeReaderWords(const WordReaderAnswer* answer, char** words, const unsigned short* scores, long count,
						 const char** out, unsigned short* outScores, long room);

// Whether the reader's best reading is enough to make text of strokes
// Rosetta leaves as ink: two letters or more, with nothing among them but
// apostrophes and hyphens, and perhaps punctuation after.
bool	ReaderWordRescues(const WordReaderAnswer* answer);

// The same, more careful, from a reader that has its readings' chances: four
// letters or more, and a chance of e^-4 at least (docs/recognition/ink-reader.md,
// "Words left as ink")
const long	kSureRescueLetters	= 4;
const float	kSureRescueChance	= -4;
bool	ReaderWordRescuesSurely(const WordReaderAnswer* answer);

// A MyScript "Text" result (the service's JSON) as readings: the label,
// then the first word's candidates where what follows it is punctuation.
// ==> false for none, or one that is more than a word.
bool	ParseMyScriptWord(const char* json, WordReaderAnswer* answer);

#endif	/* __WORDREADER_H */
