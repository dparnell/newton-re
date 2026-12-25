# About the ink reader in newton-re

A short introduction; no technical knowledge is needed.  How to use it is in the
[user guide](ink-reader-user-guide.md), and how it is built in and works in
[The ink reader in newton](ink-reader.md).

## What it is

newton-re is a rebuilt version of the Newton's software.  It reads handwriting as the
Newton did, with Apple's own reader, known as **Rosetta**.  The **ink reader** is
a second, newer reader that can help it.

It follows how the pen moved, reads a word whole rather than letter by letter,
and checks it against a list of words.  That makes it good at joined-up writing,
where Rosetta is weak.  It runs on the device, works without an internet
connection and never sends data outside the Newton.

It is a project of its own, with its own
[introduction](https://github.com/shaarkster/ink-reader/blob/main/docs/about.md)
to how it was made and what it learned from.  It was also written for the Einstein
emulator and for real Newtons, which have a smaller version in a package; that has not
been tried on a real Newton yet.  newton-re can be built with the ink reader or without it.

## With Rosetta, or first

- **Rosetta + Ink**: both read each word, and the likelier answer is written.
  They make different mistakes, so each can put the other right.  This is the
  one to try first.
- **Ink Reader**: its answer is written, and Rosetta's are kept as the other
  guesses.

Even then Rosetta is not gone.  It still decides which strokes make a word and
what is a drawing, and it reads what the ink reader is not shown, such as
number-only fields and passwords.  To replace Rosetta altogether is a hope for
later.

## How well it reads

Words with the right letters, capitals and punctuation aside:

| Words | Rosetta | Ink Reader | Rosetta + Ink |
|---|---|---|---|
| 5,552 words in twelve people's writing | 58% | 90% | 89% |
| 713 words of one person's notes | 73% | 86% | 93% |

The reader had learned from none of these thirteen people.  The first row's words were put
together by a program from real writing.  The second row's are real notes, but the
rules for choosing between the two readers were partly made with them.

## What to expect

It is experimental, it is off until it is switched on, and wrong words still
happen.  It reads English only.
