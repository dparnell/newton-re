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

				It can be given another reader's readings of the same strokes
				too (the project's own, InkReader.h), each with the natural
				logarithm of its chance.  Then a word both have gains by how
				sure each is of it, and a word only one has loses; a first
				guess without a letter in it - a number, a mark - stands,
				but for a few rules of numbers, "19705" for "1970s" (from the
				ink reader's own project: package/rules.inc).

				With second thoughts on (an experiment, the Developer panel's
				"Suggest for the word before") a word's dozen best are kept
				till the next one is read, and the two are chosen together:
				"gavel" before "us" is "gave" after all.  What is already on
				the page is left as written but doubted (TParagraphView::
				SuggestWordBefore): underlined with dots, the new choice first
				among its readings for a double tap.

				The counts are in english-words.bin (src/recognition/data, made
				by tools/recognition/wordcounts.py); without it there is no
				chooser and no checkbox.  What it gains and how it was tuned:
				docs/recognition/word-chooser.md.

				With the recognisers' traces on ("Log handwriting"):
				  chooser: 12345 ms: "son" -> "sun" after "the", 3 ms
				and, when a second thought doubts a word on the page
				(TParagraphView::SuggestWordBefore):
				  chooser: 12345 ms: "to" doubted on the page: "too" suggested, underlined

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
// `ours`: the ink reader's readings with their chances, the best first; or none.
// `cut`: the words it finds instead, "the gas", when the strokes read badly as one.
bool		ChooseWord(char** words, const unsigned short* scores, long count, char* out, size_t room,
					   const char* const* ours = nullptr, const float* chances = nullptr, long ourCount = 0,
					   const char* cut = nullptr);
void		ForgetWordBefore(void);					// the next word starts a sentence
const char*	WordBefore(void);						// "<s>" at a sentence's start, "" for what is no word

void		UseSecondThoughts(bool on);
bool		UsingSecondThoughts(void);
bool		SecondThought(const char** was, const char** now);	// the last ChooseWord's of the word before: ==> whether it is another now
void		RememberSecondThought(const char* was, const char* now, const char* word);	// to be put right when `word` is written after it
// `word` has been written after `before`: ==> whether that is to be put right, as `now`
bool		TakeSecondThought(const char* before, const char* word, char* now, size_t room);

#endif	/* __WORDCHOOSER_H */
