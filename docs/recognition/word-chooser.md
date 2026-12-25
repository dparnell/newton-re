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

What is written as a password is neither changed nor remembered
(`docs/host-settings.md`, "Passwords").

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

Left as they are: numbers, what Rosetta leaves as ink (900 or worse), and fields that
take no words.  The word before is the chooser's own last choice, so a correction
or a move to another place in the text is not seen (NOT YET).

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
written word).  With "Log handwriting" on, each word prints

    chooser: 12345 ms: "son" -> "sun" after "the", 3 ms
