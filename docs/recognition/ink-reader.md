# The ink reader in newton

The ink reader reads handwritten words.  It was written for newton-re, for the Einstein
emulator and for real Newtons, and has a [repository of its
own](https://github.com/shaarkster/ink-reader).  There are two sizes: newton uses the
full-size reader, `full/InkReader.h`, and a package with a much smaller one is for
Einstein and real Newtons, though it has not been tried on a real one yet.  The long-term
aim is for it to read at least as well as Rosetta.  It is still experimental, and is off
until it is chosen.

This page describes in depth how newton uses it.  What the reader is and how it was made
is in its own repository.  There are also a short introduction, [About the ink
reader](ink-reader-about.md), and a [user guide](ink-reader-user-guide.md); what each
setting does is in `docs/host-settings.md` too, "The handwriting settings".

Where the reader's files are in place, Prefs has more settings, at the end of the
Developer page or, on a small screen, on a page of their own, "Handwriting Readers".
Among them are:

- "Words read by": **Rosetta**; **Rosetta + Ink**, the word chosen from both
  readers' readings ("Both readers together", below); **Ink Reader**, its word
  first and Rosetta's as alternatives; and on a Boox **MyScript**
  (`boox-reader.md`).  Kept in the user configuration (`hostWordsBy` 1 or 2,
  `hostWordReader` for MyScript).
- "Compare the readers": whichever is used, every reader there is reads each
  word, and all their readings and times are logged.  One piece of writing then
  compares them all.  The writer waits for the slowest.  Off again when newton
  is started anew.

## How it plugs in

The ink reader reads a word's strokes and knows nothing of the Newton; Rosetta's code
knows nothing of the ink reader.  Between them is one small interface, `SWordReader`
(`recognition/WordReader.h`): ask, answer, give up, and learn.  A Boox's MyScript is
plugged into the same one.

| Part | Where | What it does |
|---|---|---|
| The reader | its own repository, `full/InkReader.h` | strokes in, up to five words with their chances out |
| The build | `src/cmake/InkReader.cmake`, `src/host/CMakeLists.txt` | finds or fetches the reader; puts its network and word list beside newton |
| The plug | `host/HostInkReader.cpp` | makes it a `SWordReader`: loads the files, reads on a thread of its own, keeps what is learnt |
| The socket | `recognition/WordReader.cpp` | who reads (`UseWordsBy`), and merging two readers' lists |
| The hand-over | `recognition/RosRecognizer.cpp`, `AskWordReaders` | shows the word to the reader and waits |
| The choice | `recognition/WordChooser.cpp` | "Rosetta + Ink": which reading is written |
| The settings | `host/HostWordEngines.ns` | the lines in Prefs, and what is kept |

A word goes through them so:

    pen strokes
      -> Rosetta groups them into a word and reads it
      -> AskWordReaders shows the ink reader the same strokes
         (not for a password, a field that takes no words, or a letter at a time)
      -> the answer, or after 0.7 s none
      -> Rosetta + Ink: the word chooser picks among both readers' words
         Ink Reader:    its words first, then Rosetta's
         no answer:     Rosetta's, as without it
      -> the Newton's own code writes the first and keeps the rest for the corrector

**Alone** is so not quite alone.  With "Ink Reader" the words are its own, but
Rosetta still cuts the ink into words, tells writing from drawing, and reads what
the ink reader is not shown.  A wrong cut is Rosetta's: only "Rosetta + Ink" cuts
again two words it took for one ("Both readers together", below).  To do
without Rosetta the ink reader needs its own way of grouping strokes, which is NOT
YET written.

**The settings' page.**  The lines are put at the end of the Developer page
(`AddToDeveloper`).  Where that page would then be taller than the application area,
either way up, Prefs could not open it, so they are registered as a page of their
own, "Handwriting Readers" (`|HostReaders:host|`); `readersPanel` of
`|HostDeveloper:host|` is the page they are on.  ctest `host.NewtonHostPages`
opens it at 240x320.

## Building newton with it

It is built in only when asked for (`src/cmake/InkReader.cmake`):

    cmake -S src -B build/host -DNEWTON_INKREADER=ON

- The build folder remembers the choice; the default is off.  Off, nothing of
  the reader is in newton, and the Developer panel offers nothing of it.
  Rosetta, MyScript and the word chooser are the same either way.
- The reader is taken from `-DNEWTON_INKREADER_SOURCE=<folder>`, else from a
  folder `ink-reader` beside newton-re or beside the folder newton-re is in, else
  the version newton-re was tested with is fetched (while that repository is private,
  this fails without the right to read it).  A folder with another version is
  used, with a warning.
- A tablet's build folder needs it on too, or the files `--inkreader` puts in
  the package do nothing.

Rosetta still says which strokes are a word and what is a drawing, so no
choice is without it.

## How it reads

A small network - three bidirectional LSTM layers, then a linear layer to the
letters and a blank - reads a word's strokes as a run of short pen moves, and
gives at each move how likely each letter is to have just been written.  The
word is then the likeliest spelling that follows the letters and a list of
words together (a beam search over the list held as a tree of its letters).
What is in no list costs it: a letter of an unlisted word 4 (a natural
logarithm), a figure or a mark of something with no letter at all - a
number, "?" alone, "3," - only 1, so that it can read numbers and lone
marks without making words of them (found on the Move, 2026-12-17: at 4
"1, 2, 3, 4, 5" came out as letters; 0.5 begins to read "do" as "/O").
It never cuts the ink into letters, which is what makes it good at joined
writing, where Rosetta is weak.  `InkReader.cpp` has no Newton headers and
touches no object heap, so it can run on a thread of its own.

## Its files

- `model.bin`: the network, written from a trained PyTorch model by
  the reader's `tools/full_model.py` (its header gives the format).  The
  reader's repository has a general one, which learnt from free data alone and
  no one person's hand (`network/`, with the credits it must go with).
  Configuring a build puts it in `<build>/host/inkreader/`, unless a `model.bin`
  is there already: one of your own stays, and to have a newer general one
  delete it and configure again.
- `words.tsv`: the words it may read, a `word<TAB>bonus` line each, the bonus
  the natural logarithm of a frequent word's advantage (`word` alone has
  none), and at the end `<TAB>count`, how many words there are.
  The reader's `tools/full_words.py` writes it from such lines, or
  (`--lexicons romsrc/lexicons`) from the Newton's own word lists, which is
  how the list in use is made (byte for byte, ctest `tools.InkReaderWords`).
  A build with `NEWTON_INKREADER` on makes it: `<build>/host/inkreader/words.tsv`,
  again when a list in `romsrc/lexicons` changes (target `inkreader_words`; it
  needs Python 3).

A damaged file is refused whole and the reader stays off, with a line on the
standard error naming the file: a network of the wrong length or with a
number that is none, a word list cut short or with a line that is something
else (one partly right would only read worse, and nobody would know why).
(Not found: a number in the network changed to another number.)
A word list from before 2026-12-19 has no count: give it to the tool.

newton looks for them in the folder `NEWTON_INKREADER` names, else in
`inkreader/` beside the newton program (there on Linux only: elsewhere name
the folder).  Without them there is no reader.

## In newton (`host/HostInkReader.cpp`)

It is a word reader (`recognition/WordReader.h`) beside the machine's own, if
it has one, and works with "Printing".  It reads on a thread of its own at a lower
priority (on Linux) - on the reMarkable Move about 66 ms a word, on the second
core - while the reading task sleeps, so the ink is still drawn.  After
`kWordReaderTimeout` (0.7 s) Rosetta's reading stands.  While the readers are
compared, or with "Log handwriting" on, each reader gives a line on the standard error
(newton.log on the reMarkable):

    reader: 5926371 ms: Ours read 3 strokes as "to"/4.45 "To"/-1.10; Rosetta "to": chosen among, 12 ms

the numbers the natural logarithms of their chances, the end what became of it
("compared", "chosen among", "Ours's taken", "Rosetta's taken") and how long it took.

A password is shown to no reader, MyScript included, and not logged: nothing written in a view with a `passwordLine`
slot, its own or that of a view it is in (as the mail account's lines have),
nor anything while the caret is in one (`IsPasswordView`,
`recognition/Areas.cpp`), nor anything at all while a form with a password is
open (`docs/host-settings.md`, "Passwords").

With "Log handwriting" on, Rosetta's own lines and the word chooser's are
beside it, by the same clock.

The reader's mutex and condition variable are never destroyed: the thread
still waits on them when newton exits, and glibc's `pthread_cond_destroy`
waits for its waiters, so a static one hung newton at exit.

## Both readers together

With "Rosetta + Ink" (there when the word chooser's counts are too) the word chooser
(`word-chooser.md`) chooses among Rosetta's readings, the ink reader's and its own
repairs, "Choose words that fit" ticked or not.  To its sum for a
word it adds 0.2 times how far the word is under the ink reader's best reading (natural
logarithms; 8 at most, and for a word it does not have; up to 12 the surer it is of its
best, by that one's chance above e^-2).  A word only the ink reader has
counts as 150 over Rosetta's best score, and letters of Rosetta's with an accent or a mark that no
English word has ("/eHace") are as unlikely as any letters that are no word.  Two readings are the same word when their letters
and figures are, capitals and marks aside.

Before the sum come rules made from the mistakes of both readers.  They are the
reader's repository's (`package/rules.inc`, one copy for its package for Newtons and
for newton):

- A number Rosetta misreads: "19705" is "1970s" and "loo!" "100!" when it has those
  near, "SOs" is "50s", and a degree sign has a C or F after it.  When the ink reader's is a decade that
  begins as Rosetta's number does, it is the decade.  In the sum a decade counts as a
  number does, not as letters that are no word.
- Rosetta's word stands unasked when it is on the lists, has the best score there is and
  no other is within 150.
- A first guess without a letter in it (a number, a mark) stands otherwise,
  unless the ink reader is sure of a word: two letters and a chance of e^4.25, or three and e^-4 when
  Rosetta hardly believes its own ("#00." at 464 was "too.").  A lone digit is "I" at e^4.3.

Words Rosetta took for one ("Megas" for "the gas") are cut at the gaps
(`package/cut.inc`, `CutWords`), when its guess is no known word, the ink reader reads the whole
badly (under e^-4.5) and every piece well (over e^1, two letters or more).  Of 937
single words Rosetta had no word for none is cut, nor any of 727 numbers and 360 drawings; of 300
pairs of words joined on purpose 113 are, 108 into just the two.

Left to Rosetta alone: what it leaves as ink, and passwords.  The ink reader's best reading, when another
was chosen, is the corrector's second, before the rest of Rosetta's.

What it gains, one writer's words, right when the letters are; the network
`tuned1`, which was tuned on another session of the same writer's:

| Words | | Rosetta | Ink reader | The chooser | Both |
|---|---|---|---|---|---|
| A passage on the Boox, 2026-12-17 | 128 | 109 | 120 | 115 | 121 |
| A session on the Move, 2026-12-17 | 147 | 138 | 139 | 141 | 143 |
| Together | 275 | 247 | 259 | 256 | 264 |

Neither was used to choose the weights, but leaving numbers and marks to Rosetta
came from looking at the second, which is so not quite a blind test.  Against
the chooser it made two words of the first worse ("time",
"went") and one of the second ("and").  On all 971 choices tried (with two
networks) newton's chooser chose as the experiment it was made from, but for three: two
from its counts being rounded, one from a misspelling its counts leave out.

How sure the ink reader is, and the letters with odd marks, count since 2026-12-22 (chosen on 848 words of the
same writer's, six sittings).  With the network in use it puts five of them right
("conversations", "writing", "one.", "only", "after") and none wrong; on 226 later words
the score stays 213.  With the network not tuned to the writer it also loses one ("But").

## Words left as ink

What Rosetta cannot read it leaves as ink (a score of 900 or worse), and with
"Rosetta + Ink" the ink reader is not shown it: most of it is drawings, and the ink reader
finds letters in anything.  "Read words left as ink (experimental)" in the Developer
panel (`hostRescueInk` of the user configuration, off until ticked) shows it to the ink
reader too, and its word is written when it has four letters or more and a chance of
e^-4 at least (`ReaderWordRescuesSurely`).  Its log line ends "Ours's taken" or
"Rosetta's taken" (the ink stays).  With "Ink Reader" alone any word of two letters
or more is written, as it always was.

Tried on one writer's words that had been left as ink (Boox, 2026-12-21): "evening",
replayed at the pace it was written, stays ink without this and is "evening" with it;
"stranger" passes the rule too, but "Newton" (e^-6.4) does not.  On the Boox itself
(2026-12-22) "tomorrow" was read so and a drawing left alone.  Of a page of 36 drawings
none passes the rule, with either network; Rosetta itself reads nearly all of them as
letters, as it is meant to while the note's mode is Text.  In Shapes and Sketches
Rosetta is not asked, so neither is the ink reader.

## Learning a hand

An experiment, off until "Learn my handwriting (experimental)" is ticked in the
Developer panel (`hostLearnInk` of the user configuration).  The reader then
learns from each word that was left as it was read, or put right:

- When a word is read its ink is kept (the last 64 words'), under the time its
  first stroke began, which the word's entry in the Newton's own list of the last
  forty words (`CorrectInfo.h`) carries as `hostInkWord`.
- Once ten more words have been written (`kWordsBeforeLearning`), the entry says what
  the ink was (`HostLearnSettledWords`, `views/ParagraphView.cpp`): its first
  reading, which a correction with the corrector has put there.  A word corrected
  waits for ten more again.
- Not learnt: a word deleted, typed over or joined to another, one with a letter or
  figure put against it, one in a view that is gone, one with a character the
  network does not know, and passwords, which no reader is shown.
- The reading thread learns when it has no word to read (`LearnInkWord`): three
  small steps, of the last layer only, up the slope of the logarithm of the
  true word's chance.  On a desktop some 20 ms a word, most of it reading the ink again.
- What was learnt - the last layer's 10,320 numbers, 41 KB, no ink and no words - is kept in
  `<store>.hand` beside the internal store, which only its owner may read, and is sent
  nowhere.  It is written after ten words, after 15 seconds without one, and when learning is turned
  off; ending newton sooner loses up to nine words' learning.  It fits only the network that learnt it, and a
  damaged one is refused.  `--erase` removes it.
- Turned off, the reader is as it came, and the file stays.  "Forget my
  handwriting" asks, then puts the reader back as it came and removes the file.

It learns from every word, not from corrections alone: the words read right hold
the rest in place.  Found on one writer's 781 words in the order they were written, with a
network that had never seen that hand; the settings were chosen on the first
550, and the last 231 read after learning the earlier ones:

| Learnt | Right of 231 |
|---|---|
| nothing | 193 |
| corrected words only | 194 |
| every word, at once | 209 |
| every word, after 5 / 10 / 20 / 40 more | 211 / 210 / 210 / 203 |
| after 10, three wrong words in ten left standing | 204 |
| (the network tuned on the 550 on a computer) | 211 |

newton's own code (`readink --learn 10`) read all 781 as the experiment it was made
from did.  It led for good after some 115 words.  A network already tuned on the writer gained nothing.  Not
known: how other writers fare, and what weeks of learning do.

## Tools and tests

(In a build with the reader; `readink` is `build/host/recognition/tools/readink`.)

- `readink model.bin words.tsv file.strokes...` (the reader's `full/readink.cpp`):
  each file's reading and how long it took, with the median at the end;
  `-` for the words reads letter by letter; `--chances` prints the letters'
  chances; `--learn` goes through a list of words and what they say, learning
  as newton does.  A `.strokes` file has a line for each point, `x y ms flag`, flag
  0 the pen down.
- ctest `recognition.InkReader`: a tiny network made in the test, which reads
  an "o" for each stroke: what it reads and scores, odd ink (none, a point
  that is no number, too much) and damaged files of both kinds.
- ctest `host.NewtonWordsBy` (`src/host/demo/wordsby.ns`), with that tiny
  network: the Developer panel's choices, "to" read by each of them with the readers
  compared, a password's "not" shown to none.  `host.NewtonWordsBy.real` is the
  same with the real one: the build's, or that of the folder the CMake cache's
  `NEWTON_INKREADER_FILES` names.
- ctest `host.NewtonLearnInk` (`src/host/demo/learnink.ns`), with the tiny network:
  the panel's lines, a word left alone and one put right learnt after ten
  more, one edited and one deleted not, all of it forgotten, and learning turned off.
  `recognition.InkReader` has the learning itself, and its file, damaged ones too.
- `tools/android/build_apk.py --inkreader` and `tools/remarkable/package.py
  --inkreader` put the build's files in a package, the network's credits too;
  `--inkreader <folder>` takes the network from the folder.  One tuned to a
  person's hand is not for a package that is given away.
- `test_WordChooser english-words.bin guesses.txt` takes the ink reader's readings too,
  after a `||`.

## How it compares so far

On 1,801 words by four writers the network never learned from (2026-12-24, letters and
figures only): Rosetta 61%, "Rosetta + Ink" here 90%, the package with the small reader
87%.  Years and decades ("1980s") are still read better by the small reader.

Those are with a network tuned to the owner's hand.  The general one, which a build
puts in place (2026-12-25, the same measure):

| Words | Rosetta | Ink reader | "Rosetta + Ink" |
|---|---|---|---|
| 5,552, twelve other writers | 58% | 90% | 89% |
| 713 of the owner's, on the Boox | 73% | 86% | 93% |
| 90 of the owner's, three notes on the Move | 69% | 88% | 93% |

On 154 of the owner's words written on the Boox, with the word list: the ink reader
135, Rosetta 128 (MyScript, the Boox's engine, 140).  On a short session on
the Move (2026-12-17): where both had the same word, the ink reader was right and
Rosetta wrong 4 times (for, country, today, to), the other way round twice
(and, hill).
