# A second opinion from the machine's own handwriting engine

Status: branch `boox_myscript`, 2026-12-12; in use on a Boox Note Mini C (Android 16).

An Onyx Boox tablet carries MyScript's handwriting engine, in its own
application `com.onyx.android.ksync`, and lets any application ask it.
newton can use it as a **word reader** (`recognition/WordReader.h`): Rosetta
still groups the strokes into words and reads them, and each finished word is
then shown to the reader as well, whose readings go before Rosetta's.  The
writer turns it on with "Use Boox handwriting engine" in Prefs > Handwriting
Recognition (`userConfiguration.hostWordReader`, off until set; the checkbox is
only there where the service is).  It goes with "Printing": with Cursive or
Unistroke chosen Rosetta reads nothing, and so neither does the reader: the
checkbox is then grey and does not answer a tap, and keeps its check for when
Printing is chosen again.

What is written as a password is not shown to it (2026-12-20): Rosetta reads it
alone.  Rosetta's reading stands when the reader has no answer within 0.7 s or is not
there; in a field for numbers only, for some characters only, or a letter at a
time; when Rosetta leaves the strokes as ink (a score of 900 or worse) and the reader
finds no word of two letters or more in them (an engine made to read answers
something, a letter mostly, for many a drawing; `ReaderWordRescues`); and when the reading has
a space in it, since the strokes are one word.

While the answer comes the reading task sleeps, a few milliseconds at a time, so
that the others run.  The first version waited holding the machine up, and the
inker with it: in the owner's first note 34 of 378 strokes fell in such a wait
and were drawn up to 140 ms late.

## Why word by word

The owner's three paragraphs of 2026-12-12 (Boox Note Mini C), the same strokes,
words right first of 154 (`tools/android/hwrprobe`):

| | right |
|---|---|
| Rosetta | 128 |
| MyScript, each line whole | 114 |
| MyScript, word by word as Rosetta grouped them | 140 |
| ... and Rosetta's where it answers with a space, ink left alone | 141 |

Lines are worse because on a Newton they are not lines: the writing turns to
text as one goes, and later words are written over where earlier ink was.  One
writer, one session.  An answer took 0.12 s (median), 0.62 s at most, the first
0.9 s; the tablet was off line.

In newton itself, the owner's first note with the checkbox on (64 words): 61
right, where Rosetta's own readings of the same words were right 48 times; 35 to
214 ms a word.

## Where words are cut in two

The reader is shown words as Rosetta has cut them, so "add ing" stays two words
however well each half is read.  The cut is `SegmentWordXGap`'s, and the writer's
own setting for it is the slider under the letter sets in Handwriting Recognition
(`letterSpaceCursiveOption`, 9 less the slider; 4, the slider at 5, until moved).
The owner's four notes of 2026-12-12 put through the engine at each place of it
(`rosettacalls <calls> --calls --spacing n`, calls recorded with
`NEWTON_ROSETTA_CALLS` and `demo/penreplay.ns`):

| slider | words | read while the writing went on | read at a pause |
|---|---|---|---|
| 5 (the middle) | 348 | 207 | 141 |
| 7 | 344 | 186 | 158 |
| 9 (widely spaced) | 343 | 176 | 167 |

At 7 "hour", "aquamarine" and "it?" are no longer cut, and one pair of words out of
the four notes is run together; 9 mends "mistakes" too.  "new ton" stays cut at
every place: its "ton" is one long stroke, whose middle is far from the "w".

The last columns are why a line is sometimes read all at once when the pen rests:
Rosetta reads a word as the next is begun only when it is sure of the gap, and
otherwise leaves the cut to the search over all of it.  That is the ROM's way, with
the reader or without.

## Comparing the two

With the Developer panel's "Log handwriting" on too, each word's line in
`words-*.log` has both, and who was believed:

    reader: 3472264 ms: Boox read 3 strokes as "the" "The"; Rosetta "Me": Boox's taken, 118 ms

The strokes are in `pen-*.log` whichever engine reads
(`docs/host-android.md`, "Recording a session of writing").

## The service

Read with `dexdump` from the tablet's own `ksync-release.apk`, version 32198,
and the tablet's `framework.jar` (Android 16), then tried with
`tools/android/hwrprobe`.  These are Onyx's private interfaces: **a firmware
update may change them**, and Rosetta's readings are then what is left.

- `com.onyx.android.ksync/.service.KHwrService`, exported, no permission, a
  process of its own.  It holds MyScript's licence itself; nothing of Onyx's or
  MyScript's is in this repository or in newton.
- `IHWRService` (token `com.onyx.android.sdk.hwr.service.IHWRService`), all
  one-way; 3 is `batchRecognize(in ParcelFileDescriptor, HWROutputCallback)`.
  It opens the engine by itself, so nothing is called before it.
- The file (shared memory) is a protobuf `HWRInputProto`: 1 lang, 2 contentType
  ("Text"), 4 recognizerType ("MS_ON_SCREEN"), 5/6 view width and height, 10
  recognizeText, 15 the pen's events (1 x, 2 y, 3 t sint64, 4 pressure, 6
  DOWN 0 / MOVE 1 / UP 2).
- `HWROutputCallback` 1 is `read(in HWROutputArgs)`: the JSON in a file, or as a
  string after three flags.  `result.label` is the reading,
  `result.words[].candidates` up to five a word.

`host/android/HostBooxReader.cpp` is C++ only, for the reason the rest of the
Android host is (`docs/host-android.md`).  bindService wants a
`ServiceConnection`, which is Java's; under it is the binder interface
`android.app.IServiceConnection`, which is implemented natively and handed to
`IActivityManager.bindService` itself.  libbinder_ndk is looked up as newton
runs (one call needed came with Android 12); where anything is missing there is
no checkbox, or no answer.

## Tests

ctest `recognition.WordReader` (the JSON, cut short anywhere; the merging) and
`host.NewtonWordReader` (`src/host/demo/wordreader.ns`: the checkbox, with
`NEWTON_TEST_WORDREADER=<word>`, a reader that reads that word whatever is
written).  The service itself can only be tried on a Boox.

NOT YET: languages other than English (the tablet has its resources by language,
`/system/recognition_assets/resources/`); joined writing under "Cursive".
