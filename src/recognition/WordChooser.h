/*
	File:		recognition/WordChooser.h

	Contains:	HOST ONLY: a better choice among the guesses Rosetta makes for
				a word.

				Rosetta gives up to ten readings of a word's strokes, each
				with a score, and the Newton writes the first.  The right one
				is often further down ("son" before "sun", "Me" before
				"the"), or a letter away from all of them ("coontry").  With
				the chooser on (a checkbox of the Handwriting Recognition
				slip, the hostWordChooser slot of the user configuration, off
				until it is set) the reading put first is the one that is best
				by three things together:

				  - Rosetta's score;
				  - how common the word is in English;
				  - how often it follows the word written before it.

				When no good guess is a word at all, the words of the
				Newton's own lists that are a slip away from a guess - a
				letter more, less or other, where letters that look alike
				count for half - are considered too.  Rosetta's own readings
				all follow as alternatives, so the corrector still has them.
				Words of numbers, ink, and fields that take no words are left
				as they are.

				The counts are in english-words.bin (src/recognition/data, made
				by tools/recognition/wordcounts.py); without it there is no
				chooser and no checkbox.  What it gains and how it was tuned:
				docs/recognition/word-chooser.md.

				With the recognisers' traces on ("Log handwriting"):
				  chooser: 12345 ms: "son" -> "sun" after "the", 3 ms

	DEVIATION: all of it.  No Newton headers: the host's side includes it.
*/

#ifndef __WORDCHOOSER_H
#define __WORDCHOOSER_H

#include <stddef.h>

bool		LoadWordChooser(const char* path);		// the counts ==> whether they were read
bool		HaveWordChooser(void);
void		UseWordChooser(bool on);
bool		UsingWordChooser(void);					// on, and the counts are there

// The best reading of Rosetta's `words` (Mac Roman; the lower the score the
// better, the best first) ==> whether it is another than the first, `out`
// then holding it.  It is remembered as the word before the next one.
bool		ChooseWord(char** words, const unsigned short* scores, long count, char* out, size_t room);
void		ForgetWordBefore(void);					// the next word starts a sentence
const char*	WordBefore(void);						// "<s>" at a sentence's start, "" for what is no word

#endif	/* __WORDCHOOSER_H */
