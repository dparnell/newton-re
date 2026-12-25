# Ink reader user guide

How to use the ink reader in newton, newton-re's program.  What it is:
[About the ink reader](ink-reader-about.md).  (The Ink Reader *package*, for Einstein, is another
thing and has a guide of its own: do not install it in newton.)

## Is it there?

Most copies of newton are built without it.  Open **Extras**, then **Prefs**, and
look for **Handwriting Readers** in the list.  On a large screen the same
settings are at the bottom of the **Developer** page instead.

<img src="../images/handwriting-readers-prefs.png" width="244" alt="The Preferences list, with Developer and Handwriting Readers in it">

If "Words read by" is in neither place, or its choices do not name the ink reader,
this copy of newton does not have it.  [The ink reader in
newton](ink-reader.md#building-newton-with-it) says how to build one that has.

## Switch it on

1. In Prefs, open **Handwriting Readers** (or **Developer**).
2. Tap **Words read by** and choose **Rosetta + Ink**.
3. Close the page and write.

<img src="../images/handwriting-readers.png" width="244" alt="The Handwriting Readers page, with Words read by set to Rosetta + Ink">

It takes effect at once and is kept when newton is started again.  To go back to
the Newton as Apple made it, choose **Rosetta**.

It works with printed writing: in Prefs, **Handwriting Recognition**, keep
**Printing** chosen, for joined-up writing too.  With Cursive or Unistroke
chosen these settings do nothing.

## The settings

| Setting | What it does |
|---|---|
| **Words read by** | Chooses who reads the handwriting. *Rosetta*: only Apple's reader is used. *Rosetta + Ink*: both readers read each word, and the likelier answer is written. *Ink Reader*: the ink reader's answer is written, and Rosetta's are kept as other guesses. *MyScript*: the reader built into Boox tablets is used. This choice appears only on a Boox |
| **Compare the readers** | For testing: every reader reads every word, and the answers are logged. Leave it off for everyday writing. It is off again when newton is next started |
| **Suggest for the word before** (experimental) | Puts a dotted underline under a word that the next one makes doubtful. Nothing is changed until a suggestion is picked |
| **Read words left as ink** (experimental) | Lets the ink reader try a word Rosetta gave up on and left as a drawing |
| **Learn my handwriting** (experimental) | The ink reader learns from words as they are left or corrected. It takes some hundred words to show. Correct wrong words when you can, because it learns from the words you leave as well |
| **Forget my handwriting** | Removes what was learned |

All the boxes are off until ticked.

## When a word is wrong

Double-tap it.  The other guesses are listed, both readers' among them: tap the
right one.  With "Learn my handwriting" on, a word put right teaches the reader too.

## Things to know

- **Text may be slow to appear on a reMarkable Paper Pro Move.**  The word is read about
  a second after it is finished, but with "Fast screen" on it is shown only when the pen has rested for
  half a second.  A short pause brings it up.
- **Unusual names and words are harder**, because they are not on its word list.
- **Years and prices** ("1980s", "$12.50") are read much better than by Rosetta, but
  not always right.
- **Privacy**: the ink reader works without an internet connection and never sends
  data outside the Newton.  Learning keeps numbers, not the ink or the words.  Passwords are never shown to the ink reader.  "Log handwriting", on the
  Developer page, does write down what is read: leave it off unless a log is wanted.
