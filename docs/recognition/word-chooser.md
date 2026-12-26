# Choosing better among Rosetta's guesses

Status: 2026-12-17.

Rosetta gives up to ten readings of a word's strokes, each with a score, and the
Newton writes the first.  The right one is often there but further down - "son"
before "sun", "Me" before "the", "Wus" before "was" - or a letter away from
all of them ("coontry", "Eood").  The **word chooser**
(`recognition/WordChooser.h`) puts the one first that fits.

"Choose words that fit" in Prefs > Handwriting Recognition turns it
on (`userConfiguration.hostWordChooser`, off until set).  Like the machine's own
word reader (`boox-reader.md`) it goes with "Printing", and is grey with Cursive
or Unistroke.  With both on, the chooser is asked when the reader's answer was not
taken.  The writer has nothing to do: the word is chosen as it is written.  All of Rosetta's
readings still follow as alternatives, so a wrong choice is put right in the
corrector as ever.

## How it chooses

The lowest of these sums wins, in Rosetta's scores (the lower the better) over a hundred:

- Rosetta's score;
- less 0.15 times the natural logarithm of the word's chance after the word
  before it.  The chance comes from how often the two are met together,
  falling back on how common the word is (`kBackOff`).  What is no word at all, and
  more so what mixes letters and digits, has a very small chance.

If no guess within 60 of the best is a listed word, words from the Newton's own lists
(`romsrc/lexicons`) that are up to a slip and a half from one of the first five guesses
compete too, at 150 a slip: a letter more, less or other, where letters that look
alike written (r and n, g and y, u and o ...) count for half.  A word of two or three
letters is repaired only shape for shape and only to a very common word: that is
how "IO" and "1e" become "to".  A repaired word takes the first guess's
capital and end mark.

Left as they are: numbers, what Rosetta leaves as ink (900 or worse), fields that
take no words, and passwords, which are not remembered as the word before either.  The word before is the chooser's own last choice, so a correction
or a move to another place in the text is not seen (NOT YET).

With "Words read by: Rosetta + Ink" in the Developer panel the readings of the project's own reader compete
too (`ink-reader.md`, "Both readers together").  One of them that is an earlier, likelier one with
a stray mark, "tomorrow'" after "tomorrow", is left out: marks are passed over when a
reading's chance is looked up, so it would count for as much, and a word not in the lists
may then seem likelier than a known word that seldom follows the one before.

## Second thoughts

With "Suggest for the word before (experimental)" checked in the Developer panel (off
at first; `hostSecondThoughts` in the user configuration) a word is also
judged by the one after it.  A word's dozen best readings are kept; when the
next word is read, the two are chosen together, each reading of the first with the second's best after
it (`Reconsider`).  "gavel" then "us" is "gave us".  Once is all: the word after that changes nothing
in the first.  It is only ever another word met in English: not what is no
word, a number, or the same word with other marks or capitals.

The word before is on the page by then, and it is **left as it was written**
(`TParagraphView::SuggestWordBefore`).  Until 2026-12-21 it was changed there
("Correct the word before"), but on the Move the owner noticed neither change,
one of them wrong ("quietly" -> "quickly"), even with a broken underline shown
for three seconds.  Now the chooser only suggests:

- the suggestion is put first among the word's other readings (index 1 of its
  word info, after the word itself), so that a double tap on the word shows it
  first in the corrector's list; the word info's `hostSuggestion` slot,
  `[word, suggestion]`, keeps it there after `AddCapitalized` would have put the
  word's other capitalisation ahead of it (`FAddCapitalizedEntry`, host only);
  one tap takes it, as any pick does;
- the word is underlined with dots (two by two pixels, four apart, near the
  bottom of its characters) that stay until it is dealt with: edited (a letter
  or digit joined to it; punctuation beside it is fine), replaced by a pick
  (even of itself), undone, or its paragraph's view closed (leaving the note).
  Text changed before it moves the mark along (`AdjustDoubtfulWords`, from
  `HandleReplaceText`).  The mark also goes, and its dots with it, when the
  machine lets go of the word's readings (it keeps the last 40 words':
  `DoOverflowLearning` calls `HostForgetDoubtsWithoutReadings`), since a double
  tap could no longer offer the suggestion; a word without kept readings is
  never marked.  It is drawn on the screen
  only (`PostDraw`, not when printing; never in the text).  Up to 16 marks at
  once; `MarkDoubtfulWord` is for other checks to use too ("Check Handwriting
  Context").

Only when the word just before on the same paragraph is still what was
written, and its readings are still kept: one the writer has corrected,
scrubbed or written elsewhere is left alone.  Numbers, drawings and passwords
take no part.  `HostDoubtfulWord()` answers where the newest mark is (ctest
`host.NewtonSecondThought`).

It needs "Choose words that fit" (or "Rosetta + Ink").

What it gains, the same writer's words on the Boox and the Move, 12 to 20 December 2026
(right without it, right with it; no word that was right was made wrong):

| | Words | Rosetta alone | Rosetta + Ink |
|---|---|---|---|
| Boox 12-12 | 146 | 136, 137 | 139, 139 |
| Boox 12-16 | 129 | 119, 121 | 123, 124 |
| Boox 12-17 | 128 | 116, 118 | 121, 122 |
| Move 12-17 | 147 | 141, 142 | 143, 145 |
| Move 12-20 | 149 | 121, 122 | 133, 135 |
| Boox 12-20 | 149 | 118, 122 | 139, 140 |

Before it was held to words met in English it made "captain" "cqptai7" and "every" "eœny": a word after
a word that is none is judged by how common it is alone, which is more than after most words.

## The counts

`src/recognition/data/english-words.bin` (2.4 MB; 73,849 words, 362,088 pairs)
is made by `tools/recognition/wordcounts.py` from two million English sentences
of [Tatoeba](https://tatoeba.org) (CC BY 2.0 FR) and the Newton's word lists.
Pairs met fewer than three times are left out, which cost nothing in the
test.  The build puts it beside `romsrc-objects.bin`, where newton looks
(`HostWordsFile`; `NEWTON_WORDS` names another); without it there is no
checkbox.  English only.  The reMarkable package carries it; the Android and
ESP32 builds do not yet (NOT YET).

## What it gains

One writer's notes, on a Boox and a reMarkable Paper Pro Move, 2026-12-12 to 17; a word is
right when its letters are, case and punctuation aside.

| Notes | Words | Rosetta's first | Chosen | Made worse |
|---|---|---|---|---|
| Two, the weights tuned on them | 298 | 240 | 264 | 0 |
| Four, kept back | 177 | 132 | 148 | 4 |

Tuned on either of the first two notes alone, it did as well on the other (within
two words).  One rule (listed words are not repaired) was changed after the kept-back notes had
been seen, so they are not quite a blind test.  Rosetta had the right word
in its list for only 260 of the 298; the repairs are what goes past that.  Made
worse: "or" read as "on" twice, and two names, "Boox" and "Foobar".

Sentences sharing four words in a row with any of these texts were left
out of the counts (`wordcounts.py --leave-out`).

Then, with the chooser in use on the Move and nothing tuned since: 78 words,
Rosetta's first 66, chosen 70, one made worse ("warm" read as "warn").  Asking more of another guess when the first
is itself a known word was tried for that, and lost more than it mended.

On the Move a repair at first took 110 to 350 ms, with the rest of the Newton
waiting; counting slips for lengths one apart at most, without a table, gives the same answers some
thirty times faster.

## Tests and traces

ctest `recognition.WordChooser`, which also chooses for a file of guesses
(`test_WordChooser english-words.bin guesses.txt`: how the table was made), and
`host.NewtonWordChooser` (`src/host/demo/wordchooser.ns`: the checkbox, and a
written word); `host.NewtonSecondThought` (`secondthought.ns`: the word before put
right on the page).  With "Log handwriting" on, each word prints

    chooser: 12345 ms: "son" -> "sun" after "the", 3 ms
