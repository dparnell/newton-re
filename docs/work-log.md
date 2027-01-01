# Work log

The record of finished work, newest first, moved here out of
`docs/next-steps.md` so that that file can stay a short account of where
things stand and what is next.  Each entry is as it was written when the
work was finished: a "Next" or NOT YET inside an older entry may since
have been done (a newer entry, or the subsystem's own page under
`docs/`, says so).  The subsystem pages are the reference for how things
work; this log is how and in what order they came to be, with the host
bugs and ROM bugs found on the way.

## 2027-01-01: Docking with NCX over TCP

NCX 3.0.2 backs up and restores a newton that calls it with the Dock TCP
package.  Two faults stood in the way, both the reconstruction's; the third
was found with another desktop program:

- **The host's TCP tool answers `sbav`**, the bytes that have come and not been
  read: the idling docker asks it to see whether the desktop has spoken, and
  NCX waited at "Fetching stores..." for ever.  `HostSocketAvailable`
  (`hal/host/HostSockets.h`); on the ESP32 it needs `CONFIG_LWIP_SO_RCVBUF`.
  ctests `comms.Endpoint`, `host.NewtonDockNCX`.
- **`TRootView::IdleViews` walks its idlers with a `CArrayIterator`**, as the ROM
  does: with an index of its own, an idler that removed an earlier one as it ran
  had another's time changed, or crashed past the end (a docking slip closing
  did).  The ROM's walk does not see an idler added meanwhile, a ROM bug now
  fixed beside it.  ctest `views.Views`.
- **A third protocol extension is found** on a 64-bit host: `TDockerDynArray::Find`
  read 4-byte words where `Add` writes 8-byte ones, so a desktop's own extension
  overwrote the second and was answered 'unkn' (seen with newtdump).  ctest
  `comms.EzEndpointPipe`.
- `tools/dock/ncx.py` stands in for NCX (`docs/comms/README.md`, "The desktop
  connection").
- A command that comes with the one before it is read into the docker's pipe,
  where `BytesAvailable` does not look (the ROM's): an idling Newton does not
  see it.  Not seen in these sessions, but Einstein's notes have NCX sending
  `pass` and the next command so (its TCP is cut at each `newtdock`).  NOT YET
  done here.
- NOT YET: tried with NCX on a device.

## 2026-12-25: The ink reader

- A second reader of handwriting, a small network that reads a word whole, beside
  Rosetta or before it: "Words read by" in Prefs.  It is in a repository of its own
  and built in only with `-DNEWTON_INKREADER=ON` (`src/cmake/InkReader.cmake`); such
  a build makes its word list from `romsrc/lexicons` and puts its network in place.
- "Rosetta + Ink": the word chooser chooses among both readers' readings.  Of 5,552
  words in the writing of twelve people it never learnt from, 89% are right, with
  Rosetta alone 58%.
- Experiments, off until ticked: "Suggest for the word before", a dotted underline
  under a word the next one makes doubtful; "Read words left as ink"; "Learn my
  handwriting", which keeps numbers beside the store and neither ink nor words.
- Passwords are shown to neither the reader nor the chooser, and are never learnt.
- Where the Developer page would be taller than the screen, either way up, Prefs
  could not open it (found at 240x320), so the settings then have a page of their
  own, "Handwriting Readers".
- With the reader newton did not build for Windows: `HostInkReader.cpp`'s <thread> reached
  `intl/Locale.h` for <locale.h>.  It is a library of its own now, `host_ink_reader`,
  without the Newton include paths.
- `docs/recognition/ink-reader-about.md`, `ink-reader-user-guide.md` and
  `ink-reader.md`; the settings in `docs/host-settings.md`.  ctests
  `host.NewtonWordsBy`, `host.NewtonSecondThought`, `host.NewtonLearnInk`,
  `recognition.InkReader`, `tools.InkReaderWords`.

## 2026-12-24: The debugger in a web browser

- The owner asked for the debugger's window as a small web server, so that it
  does not cover the views being debugged and a machine with no keyboard can
  have one: `--debugger web|lan[:port]`, `NEWTON_DEBUGGER`, or the Developer
  page's two new boxes (`docs/host-debugger.md`, "In a web browser";
  `host/HostDebugWeb.cpp`, `HostDebugger.html`).  Every request wants a key,
  and only this computer is listened to unless others are let in.
- The page also shows the open views.  With no page open the window opens on
  the Newton as before.
- ctest `host.NewtonDebuggerWeb`; the Developer page is now in
  `host.NewtonHostPages`, which checks that pages fit a 240x320 screen.
- `HostSockets.cpp`'s table of sockets is locked as one is added: three
  threads of the host's make them now.

## 2026-12-24: A debugger on the screen

- The owner asked for a debugger in the environment itself, in the manner of
  Smalltalk's and Common Lisp's: an error nothing catches stops the script and
  opens a window with its calls, their variables and a line run in the call
  chosen; the script goes on by Continue, Restart, Return or Stop
  (`docs/host-debugger.md`; `host/HostDebugger.cpp`, `HostDebugger.ns`, the
  hook and the unwinding in `frames/Interpreter.cpp`).  On from Prefs'
  Developer page or `NEWTON_DEBUGGER=1`; ctests `host.NewtonDebugger.<size>`
  and `host.NewtonDebuggerAtBoot`.
- Found on the way: a modal dialog opened inside a `viewDrawScript` is clipped
  to that view, and what it uncovers as it closes is not drawn again.
- Not in the T-Deck's build; no source display and no stepping.

## 2026-12-24: breakOnThrows usable in newton

- `breakOnThrows` (and `BreakLoop()`) froze newton: its REP has the ROM's null
  in translator but the host's stdio out translator, and only the null *out*
  translator ends a break loop that nobody can answer.  A break loop now reads
  the terminal (`host/HostBreakLoop.cpp`), the reading done by a thread
  outside the Newton (`host/HostConsole.h`) while the newt task sleeps, so the
  other tasks run and the window closes.  With no input left the loop ends,
  in `newtonscript` too (DEVIATION in `PStdioInTranslator::Idle`).
- The README's "Debugging NewtonScript" says how to use it; ctests
  `host.NewtonBreakLoop` and `host.NewtonBreakLoopNoInput`.
- The T-Deck's console still has the old behaviour: its lines are run by the
  newt task, which a break loop holds (`host/esp32/main/newtonmain.cpp`).

## 2026-12-19: The Android application's files

- An update of the application could go on booting from the old object
  file: the copy in its private directory was replaced only when the size
  differed, and the object file is padded, so that builds days apart are
  all 5324800 bytes.  `AndroidMain.cpp` compares the bytes now, and writes
  the new copy beside the old one and renames it.
- The APK had no `english-words.bin`, so "Choose words that fit" had no
  counts on Android.  `build_apk.py` packs it and the application copies
  it out beside the object file, where `HostWordsFile` looks.

## 2026-12-19: Passwords kept out of every record of handwriting

- "Log handwriting" gave a written password away in Rosetta's lines, and in
  the pen's strokes: the Boox's `pen-*.log`, and the reMarkable's, which is
  kept in every session.  While the mail account's form is open none of them
  records anything (`host/HostPasswordForm.h`, `docs/host-settings.md`
  "Passwords").
- A word read in a password line was also added to the writer's own words
  (`AutoAdd`), as any unknown word is: the lines are `_noAutoAdd` now.
- The machine's own reader (the Boox's) is not shown what is written in a
  password line, or while the form is open (`WritingPassword`,
  `recognition/RosRecognizer.cpp`; `IsPasswordView`, `recognition/Areas.cpp`);
  ctest `host.NewtonWordReader`.

## 2026-12-17: choosing better among Rosetta's guesses

- `recognition/WordChooser`: of the readings Rosetta gives for a word, and the
  listed words a slip away from them, the one that fits best - by Rosetta's score, how common the word
  is and how often it follows the word before - is written. A checkbox of the
  Handwriting Recognition slip, off until set. On one writer's 475 words, 372
  right became 412 (`docs/recognition/word-chooser.md`).
- The counts of English (`src/recognition/data/english-words.bin`) are made by
  `tools/recognition/wordcounts.py` from Tatoeba's sentences.
- The slip's checkbox code serves two checkboxes now (`MakeReaderBox`).
- Next: the word before taken from the text itself, so that a correction or
  a moved caret counts; the Android and ESP32 builds.

## 2026-12-21: The window's look at a display being drawn in

Newton fell over on the Boox (a signal 0xb in `RenderThread`) as an
application's page opened, once, and not again.  The window looks for what changed
while the Newton's task may be drawing: a row that differed at the `memcmp`
could be as it was a moment later, and the search for its first differing pixel
then had nothing to stop at and ran off the end of the memory.  There since the
first Android window.  Android's (`src/host/android/HostWindow.cpp`) now looks at
a copy of the row, which is also what it remembers as shown, so a change it did
not draw is no longer taken for drawn; the reMarkable's
(`src/host/remarkable/ChangedRects.h`) stops at the block's end.  ctest
`host.ChangedRects` has a pixel changed on another thread meanwhile: the old code
crashes in it.  Android's own loop has no test on another host.

## 2026-12-21: A tap on the button bar's arrow scrolls once

On the reMarkable Move a tap on the button bar's down arrow sometimes sent
Notes past two notes into the last one's paper.  The Move's pictures (the
Newton's own and the glass's) agreed, and a trace of each tap and scroll
showed one tap of a tenth of a second making 14 scrolls.  The arrows are protoExtrasControlButtons, whose
viewClickScript sends buttonPressedScript (PostCommand aeScrollDown) again and
again until the pen lifts, with no pause: the SA-110 took long enough over a
turn that a tap scrolled once, the host does a turn in well under a
millisecond.  Paced now as abstractArrow's repeat already was (DEVIATION):
once at once, again after 20 ticks, then every 6 while held.  ctest
`host.NewtonButtonBarArrow` (`demo/buttonbararrow.ns`) taps it through the
window's pen for 150 ms and wants one note further; unpaced it went two.
On the way: "the line across the page does not make a note" was lines drawn
in an empty note, which make another empty note that looks the same (the
notes' times showed every line had made one).

## 2026-12-20: The Move's pen line drawn as the Newton's ink

Writing on the reMarkable Move showed "a line, a gap, a line" until the
writing was tidied, anywhere on the screen.  Found with a new snapshot of the
glass itself (`kill -USR2` also writes `panel-N-glass.pgm`, the panel's
image) taken twice a second while the owner wrote, and the pen log: the pen
line the window draws ahead of the Newton's ink followed every pen event,
four or five to each of the Newton's 80 samples a second, one pixel wide,
where the ink cuts a quick curve with straight pieces from sample to sample
and is wider; and the ink's update over the line's, still under way on the
panel, left the dots at its edge paler.  With the line off
(`NEWTON_RM_PEN_OVERLAY=0`) the gaps were gone; holding the ink back 200 ms
showed every letter thicken after it was written (taken out again).  Now the
line is the live ink itself: the tablet driver keeps its samples' points
(`HostTabletKeepSamples`, `HostTabletNextSample`), the window rounds them as
the inker does and joins them with the inker's own line (`InkerLineSpans`,
which `InkerLine` now uses) at the live ink's pen size (none at 0: a button,
a slider), and the Newton's ink then finds every pixel already on the glass
and is not sent (`PaintInk` answers what went darker).  A lift too short for
a sample to see is no break in the line, as in the ink.  `epaperstub.py`:
all 26 ink updates already on the glass; on the Move 1,422 in a session, and
the owner saw no gaps and no thickening.  Tests: `qd.Draw`, the pen and ink
ctests.  Then, checked against the code rules: the samples' ring is
`hal/host/PenSamples.h` with its own ctest (`hal.PenSamples`), the pen size
is read through an atomic (`gHostLiveInkPen`) instead of the inker task's
field from the window's thread, `InkerLine` cuts its box once, and a pass
of the window sends its line as one update.

## 2026-12-20: The Move's writing tidied after half a second

"Writing tidied" (the reMarkable's pen rest before what was written goes out
in the quality waveform, `NEWTON_RM_INK_REST`) is half a second by default,
not 1.5 s: tried at 0.5 s on the Move, the ink cleared sooner after the pen
stopped, and the owner preferred it.

## 2026-12-18: The pen overlay follows the pen calibration

- On the Move the live ink thickened towards the right of the screen
  into two lines with a gap, in every application, until the writing was
  tidied (recognised, turned to ink text, or a sketch's pause).  Newton's
  own picture (`kill -USR2 <newton>`: panel-N.pgm, once a second while the
  owner wrote) was clean, so the second line was the pen overlay's: drawn
  from the pen's raw place, while the Newton's ink goes through the pen
  calibration, which on the Move's store scales x about 1% below the
  factory's (16197 against 16384).
- `HostTabletCalibrated8` (hal/host/HostTablet.h) applies the driver's
  calibration to a window point, the shim `HostWindowCalibrated8` gives it
  to the window, and the overlay's points go through it and the new
  `PanelTurn::ImagePoint8` (Point8 undone; host.PanelTurn checks the round
  trip for every pixel and turn).  The owner: "single line now, no
  doubling".

## 2026-12-20: The ink drawn at the size the user chose

`SetInkerPenSize` (the pen size in Prefs, and at boot) only remembered the
size: the host's stand-in for it was written before the inker was
reconstructed, and never told it.  The live ink was therefore drawn at the
inker's first size, 2, whatever was chosen (the ink kept with the stroke had
the right size).  It now sends the inker command 12 + the size, as the ROM
does (an RPC, nil or the error answered), so the next stroke is inked at
that size.  The default is 2, so nothing changes until another is chosen.
ctest `host.NewtonLiveInk` draws a level stroke at 4 and at 1 and measures
the line (the thinnest column: a level stroke may step a row after the
calibration).

## 2026-12-19: A call made just after another is no longer hung up by it

ctest `host.NewtonPhoneCall` failed now and then in a full run ("the second
call: waited in vain"), the Newton sending `AT+CHUP` right after the second
`ATD`. 2026-12-11 had fixed one way this happens (`ForgetLastCall`: an end
still queued in the comm tool when the next call is dialled); two were left:

- The last call's end already on its way from the tool to the transport when
  the next call is dialled. The ROM's `EventOnHook` cancels whatever call there
  is. The host's provider now passes an on-hook over while the module is
  dialling or in a call (`HostCell.ns`, `WatchOnHook`, DEVIATION).
- The module telling the last call's end (`VOICE CALL: END`, `NO CARRIER`) only
  while the next `ATD` waits for its answer: the engine took it for the new
  call's. What comes before the answer is now the last call's
  (`HostCellular.cpp`, `kRequestDial`).

For the first, `HostCellularStatus` says dialling from the moment a call is
asked for, not from when the engine's thread gets to it. Tests:
`hal.Cellular` `TestRedial` (a module that tells the end late) and a redial in
the same breath in `demo/phonecall.ns`; both fail on the old code. Tried
against the pretend module only, not yet on a telephone.

## 2026-12-17: The Move sleeps when the Newton does (branch rm_ghost_cleanup)

- With xochitl stopped nobody held a wake lock, so off its charger the tablet
  could suspend under the pen.  newton holds one now and lets go of it only
  while the Newton is off (`remarkable/Slumber.cpp`; `docs/host-remarkable.md`,
  "Sleep"); the lock screen stays on the glass; the power button is the Newton's
  switch, and held it closes newton.  Checked with `epaperstub.py --sleep`.
- A word's ink could stay invisible for seconds: the word before, recognised
  and taken away inside the rectangle of the next stroke, was taken for
  something dragged by the pen.  Only what goes lighter within 16 pixels of
  the stroke counts now (`remarkable/HostWindow.cpp`); on the Move every word's
  ink appeared at once (191 strokes, median 49 ms after the pen).

## 2026-12-17: The Move's panel without AppLoad (branch rm_ghost_cleanup)

- newton can drive the Paper Pro Move's panel itself, through the tablet's
  own screen library with xochitl stopped: a waveform for each update, where
  AppLoad has one for its window (`remarkable/EpaperPanel.cpp`,
  `package.py --direct`; `docs/host-remarkable.md`, "The panel without
  AppLoad").  The trial that chose the waveforms is
  `tools/remarkable/epdtest.py`; `epaperstub.py` runs the panel on another
  host.  Tried on the Move: what is not ink is now held until the Newton has
  finished drawing it, and sent once.
- Writing only adds until the pen rests, then is tidied in one update; changes
  with grays go in the animation's waveform, which is what took the stutter out
  of the Extras Drawer and the button bar; the Newton's view effects are off.
  The owner chose each on the Move.  Prefs' Screen page turns all of it on or
  off ("Fast screen", from the next start), with its own settings under it,
  dimmed while it is off (`docs/host-settings.md`).

## 2026-12-17: The reMarkable's ghosts cleaned up (branch rm_ghost_cleanup)

- With the ink in the pen's waveform the Move ghosts badly.  The window now
  clears the ghosts itself, by a full refresh when the screen has been still
  for a time chosen in Prefs (Screen, "Pen ink: clean up"), or a second
  after a new page (`remarkable/GhostCleaner.h`, ctest `host.GhostCleaner`;
  `docs/host-remarkable.md`, "The ghosts cleaned up").
- Ink has two choices more, the pen's waveform while writing and fast or
  gray once the pen has rested.  AppLoad sleeps a second after a refresh
  mode, holding up the updates behind it on that connection: the modes go
  over connections of their own (`QTFBPanel::SendSlow`).

## 2026-12-16: The pen log keeps pressure, tilt, hovers and each point's own time

For training handwriting recognisers on the owner's writing,
the Boox's "Log handwriting" pen file now keeps what the pen reports
beyond its position, before the owner's handwriting passage is written
(what is not recorded then cannot be measured later):

- `host/HostPenRecord`: `HostPenSample` (time, pressure, tilt,
  orientation) on a down or a move, and `HostPenRecordHover`; lines
  `ms what x y pressure tilt orientation`, what 3 a hover.
- `host/android/HostWindow.cpp`: each point's time from the motion event
  (and from its history for batched points - before, a batch's points all
  had the time it was handled at, a dozen to a millisecond in the Boox logs
  of 2026-12-12), its pressure, tilt and orientation; the stylus's hovers
  recorded (not given to the Newton).
- `host/HostPenReplay.cpp` reads a line at a time, its first four numbers,
  hovers passed over: a Boox log of 2026-12-12 and a copy with the new
  fields and 22 hovers added both play as the same 3001 events.
- `host.PenRecord` tests the new lines.

Found on the way: a MessagePad's tablet gives a 3-bit pressure with every
sample, which the ROM stores in the stroke and its recognisers drop
(`recognition/Stroke.cpp`); our hosts give a fixed 3.  NOT YET: the
reMarkable's `NEWTON_RM_PENLOG` has no pressure (QTFB reports 0 to 100).

## 2026-12-16: the ROM's calls against ours, function by function

`tools/newton-rom/analysis/callcheck.py` (new), so that a mistake like
the Newton Press -8009 bug (our `CorrectAnyBadStyleRuns` threw where the
ROM never does; fixed on newton_press_fix, PR #11) is found without a
test reaching it.  For each `// ROM` citation followed by a body, the
ROM function's calls (BLs and tail-call Bs in its extent, the jump table
resolved) are counted by callee name and compared with the calls in our
body; differences are listed, the closest matches first.  On this tree
(before the Newton Press fix) it flags `CorrectAnyBadStyleRuns` with
Throw 1/2, ObjectFlags 1/2.  `tests/test_callcheck.py` checks the source
side without the ROM.

Most first-run differences were not mistakes, and the tool was taught
each kind (from 6126 functions flagged down to 2248, of 13831):

- the compiler's helpers and the exception machinery (`__rt_sdiv`,
  `setjmp`, `AddExceptionHandler`), the RefVar helpers, `FixedMultiply`,
  and the DDK's all-capital macros: left out;
- one name in the ROM, another in ours (`GetFrameSlotRef`/`GetFrameSlot`,
  `memcpy`/`BlockMove`, `memset`/`ZeroBytes`, `OutOfMemory`/`Throw`), and
  our functions named otherwise than the ROM function they cite
  (`ThrowOSErr` is `_OSErr`), learnt from the citations;
- our own small helpers (`ThrowSoundErr`, `ThrowPipe`) where the ROM has
  the code inline: looked into, two levels deep;
- a catch block passing the exception on (`Throw(name, data,
  destructor)`, the ROM's `NextHandler`), and `RefVar x(...)` (a variable,
  not a call): not counted;
- extra member calls in ours (may be virtual, which the ROM's BLs do not
  show): not flagged;
- the extent of a ROM function ends at the next symbol of any kind (the
  next code symbol ran `BPNetEvaluate` into its tables).

Marked but kept, sorted last: fewer calls in the ROM where its call
follows a join (two of our calls merged into one, *join*), and more in
the ROM where ours makes the call in a loop's test (compiled before the
loop and again at its end, *loop*).

Read against the ROM by hand, all harmless: `FSetUnion` (two `return
Clone(..)` merged), `FindPageByValue` and `InsertHorizontalSpace` (one
call of ours, a copy in each of two branches in the ROM), `SendPSHeader`,
`ComputeArgFrame`, `RemoveExportTables`, `ParseFile` (loop tests),
`FSoundOpen`/`ReadSeek`/`FSoundClose`/`UnionSoupAddTags` (our helpers;
the tool fixed), `AreaInfoConfigure` (a variable named `remove`),
`CleanUpDockerIfError`, `SlowGetFrameSlot` (rethrows).  Left to read:
`docs/next-steps.md`, "The ROM's calls against ours".

### 2026-12-17: the throw and error flags read, and the closest matches down to 0.90

The flags with a difference in a throw or an error call at 80% agreement
or more, and then every flag at 90% or more, read against the ROM.  What
was really wrong, and is fixed:

- **Stores.**  `GetStoreSizes` and `ReadStoreRootData` answer the store's
  error, as the ROM's do, and their callers throw it (`MakeStoreObject`,
  `StoreTotalSize`, `StoreUsedSize`, `StoreGetPasswordKey`,
  `StoreSetPassword`); ours dropped it.  `Prescan` counts a symbol 5 and
  nil 3, the ROM's estimate of an object's size.
- **A host bug**: `TStoreObjectWriter`'s constructor had a check put between
  an `if` and its `else`, so every object written made a new precedents
  table and the shared one was never given back.
- `TStoreWritePipe::Complete`: the ROM drops the compressor's `Flush`
  error.  Ported, and fixed beside it (`ROM BUG (fixed)`).
- `TParagraphView::HandleWord`: the ROM reads the spec's `insertOffset` and
  `replaceChars` as raw Refs, four times too large.  Likewise.
- `TParagraphView::HandleReplaceText`: the tab stops that came with the text
  are taken also when the text removed had a tab and others are left.
- `TSerialEndpoint::WaitForEvent` answers `MemError()` when its event cannot
  be made.
- `FIaAtWork` gives back the phrase it was matching when a parse is stopped.
- `ExceptionNotify` also asks the frames heap for an array of 256 before it
  goes on, as it asks the pointer heap for 1K.
- `Gestalt` of neither an integer nor an array is nil; `FillPreconditions`
  and `StorePackagesUnavailable` make the checks whose answers the ROM does
  not use but which throw; `DoKeyEvent` sends the key help to the receiver
  without a test of ours; `GetDisplayItem` answers the ROM's empty string.

`BackupPackage` was marked as lacking its progress callback: the ROM never
looks at it.  Gaps met that were marked already and stay: `GetHeapStats`'
releasable memory, `DoNewtCTestCase`, `SCCPowerInit`, a RAM store
compacting in place (`ChooseWorkingBlock`), `TICHandler::Send`.

The tool learnt: inline helpers in our own headers; `DisposePtr` is
`DisposPtr`; and three more marks, for differences that are ours to have -
*virtual* (a name some class declares virtual: the ROM calls it through the
vtable), *inline* (`ZeroBytes`, `SetRect`, `GetCString`, ...: written out in
place by the ROM's compiler) and *fixed* (a function that fixes a ROM bug
beside the ROM's behaviour).

### 2026-12-17, later: unnamed functions, and down the list to 0.60

The tool now knows the ROM's unnamed static functions (`mov ip, sp` and a
push begins one): the function before ends there, they are compared
themselves when cited, and calls to them are looked into two deep.  With
that, 13843 functions are compared, 2007 differ, 965 of them with a
difference not marked.  Nearly all at 0.86 and above were read; below
that only those whose differing callee could change what the machine does.

**Pop-up menus opened in the wrong place.**  `DoPopup` gave the picker an
empty box at the view's corner plus the offset, and `TPickView::SetupForm`
hung the menu under the box to make up for it.  In the ROM the box is the
view's own (its outer bounds, when y is no integer), and a menu goes
*beside* its button, level with it, or over the box at the offset given.
Checked against the original ROM in Einstein: the Notepad's New, "i" and
Action menus and the print slip's Now/Later all lie where ours now lie, to
the pixel.  `DoPopup` with no items, or with popups inhibited, now sends
the callback context its `pickCancelledScript`; over a modal dialog the
popup is modal itself; it clones `canonicalPopup`; a nil callback context
opens it too (only true does not).  `AdjustPopupInRect` answers whether it
went above also when the menu fits on neither side.  The demos tap at
fixed places, so those that pick from a menu were moved (walkthrough,
walkthrough2, print*, soak, inetsetup, recordnote, monthoverview).

Also fixed:

- **Soups and cursors.**  A cursor is registered in a soup that joins its
  union (`SoupAdded`): before, a cursor open when a card went in did not
  hear of the changes in the card's soup.  The natives that write, make,
  delete or resize a store object leave write protection to the store, and
  writing a whole object (`StoreWriteWholeObject`) writes over it, its size
  kept.  `EntryUndoChanges` uses `UncacheIfFaultBlock`.
- **Views.**  A modifier key redraws every on-screen keyboard that shows the
  modifiers, not the first (`TRootView::HandleKeyIn`); `GetView(context,
  name)` searches from the root; `DrawShape` forces the scaler on.
- **The newt world's idle** lets the screen lock go after the delayed
  actions.
- **Docking**: a password accepted on the retry marks the connection made.
- **Handwriting**: `StrokePreprocess` gives back its strokes when it fails,
  `NetPatternMultiCreate` the patterns it had made, `StrokeReInit` reads the
  tablet's scale again.
- **The journal** reports a replay's end to the test agent, whose report
  without a text is an empty block.

`HandleKeyIn` was a misreading with a pattern to it: a `return` put after a
virtual call, where Ghidra ended the function (before `fix_virtual_calls`).
The tool cannot see that kind when no other call differs.

**The calls wholly missing, below 0.80** (and under 0.60): the 110
functions without a comment that explains it where the ROM makes a call
about an error, a lock, a disposal or a message and ours makes none.  Most
are no mistake: our macros (`WREC_TRY`, `MUX_CALL`) and wrappers
(`SendSoup`), the work done in line or under another name, or a gap noted
elsewhere (the stroke queue's semaphore).  What was wrong, and is fixed:

- **Signatures.**  `GetRandomSignature` drew from a fixed seed of the
  host's, so the first card or soup made in any run had the signature of
  the first in any other.  It now uses the machine's generator with a state
  of its own, taken when the first store object is made (`gStores` + 8), as
  the ROM does.  Those already on a store stay as they are.
- `CPipe`'s seven scalar readers (`>>`) throw -2 when the pipe ends inside
  the value; ours went on with rubbish.
- `Signum` of a real answers a real (`Signum(-2.5)` is -1.0).
- The inker's calibration seeds the machine's generator, not the host C
  library's; `srand`'s seed is cut to the ROM's 32-bit word.  A boot on a
  new store calibrates, so the seed goes through `GetMachineRandomSeed`
  (`NEWTON_RANDOM_SEED` holds), and NewtHack's test, now in another
  dungeon, takes a slanting walk up for a walk up; the Daleks tests seed
  the generator just before the game deals its board.
- `TStrXrDomain` and `TXrWordDomain` are disposed of (`TDomain::Dispose`).

The ROM's rectangle code reads halfwords with unaligned word loads (`ldr r0,
[sp, #2]` then `asr #16` is the halfword at 2, and without the shift the low
half is the one at *0*): mind it when transcribing a Rect's arithmetic.

## 2026-12-15: Newton Press books open (branch newton_press_fix)

- Books made with Newton Press (UNNA's *The Rime*, *The Heart of
  Darkness*) were listed in the library but `OpenBook` threw evt.ex -8009.
  The cause was a reconstruction mistake in `CorrectAnyBadStyleRuns`
  (`views/StyleRuns.cpp`), not a ROM bug. The ROM returns as soon as the
  runs cover the text (`total >= textLength`), so its `RunsDelete` branch
  is never reached. We cut runs that were longer than the text, and threw
  -8009 when they were read-only. A Newton Press paragraph's runs are
  read-only in the package and longer than the text it shows.
- Now as the ROM: long runs are left alone, short ones grown (read-only:
  -8009). `views.Views` pins both read-only cases. Both books open and turn
  to page 3 with their styles (checked by eye on the screen snapshots).

## 2026-12-13: TLS on Android; what a crash there says (branch android_tls)

`tools/android/openssl-android.sh` builds a static OpenSSL with the NDK,
and `TrustAndroidAuthorities` (`HostTLS.cpp`) loads the tablet's own certificate
authorities, which a directory lookup misses (the files are named by the old
hash).  `test_HostTLS trust <host> <port>` tries a server by hand: on the Boox
the mail servers of two providers were trusted, a self-signed certificate and
one for another name refused.  The application asks for the INTERNET permission,
and a crash there writes its C stack as image offsets (`docs/host-android.md`).

2026-12-14, merged with main: `src/CMakeLists.txt` looks for the TLS library before
any subdirectory.  `print/` did, after `comms/`, so the first configure of a build
directory left out `comms.HostMailKey`, `comms.HostMailTLS` and
`comms.HostMailStartTLS`.

## 2026-12-13: Mail on the other builds: the ESP32's source list, TLS in the reMarkable release (branch email_transport)

- `newton_sources.cmake` regenerated. `idf_sources.py` now keeps
  `host/HostMailNatives.cpp` and leaves out programs in an area's `tools/`
  (`recognition/tools/rosettacalls.cpp` has a `main`). The list had also been
  missing `RecogTrace.cpp` and `RosettaCalls.cpp`. `tools/tdeck/idf_check.py`
  (new) finds nothing wanted and not listed. Not built for a board.
- The release workflow's reMarkable job links newton against the tablet's
  OpenSSL 3, so a downloaded newton has Mail and ipps:// printers.
  `openssl-arm64.sh` takes the packages from Launchpad over https and knows
  22.04's `libssl3`. The job's steps were run by hand with 22.04's packages.
- `tools/host/wincheck.sh` (new): the tree cross-built for Windows on Linux,
  with a case-insensitive file system imitated - what 47d876fe had to mend
  fails in it.
- The mail demos wait on conditions throughout, no longer for fixed times.

## 2026-12-13: mail passwords sealed (branch email_transport)

The accounts' passwords are encrypted in the store, with a key in
`<store>.key`, and the account slip shows a kept one as stars with a Show button
(`docs/comms/mail.md`, "The password").  Found on the way: the flash store
leaves a replaced object's bytes in the file until its block is compacted, so
passwords since changed or removed could still be read in it;
`HostWipeDeletedObjects` blanks them (ctest `stores.FlashStore`).  The slip's
pickers had no `viewLineSpacing`, so their labels sat ten pixels above the
input lines'; its rows are even now.

## 2026-12-13: Return on Newt's Cape's location line (branch email_transport)

Two slips of the reconstruction's, found by the owner on the Boox.  Return on
the on-screen keyboard took the machine down: Newt's Cape closes the keyboard in
its key down, and `TKeyboardView::HandleKeyPress` went on reading the context
from the view that was gone; the ROM (0x000fc5a8) copies it before the key down,
and now ours does.  Then the page never came: `AddDeferredSend` and its
neighbours (AddDelayed/AddDeferred/AddUndo Action, Call and Send, PostCommand,
PostCommandParam, PostAndDo) answered nil where the ROM answers true, so the key
was not taken and the return went into the address, whose host was looked up
with it on the end.  Both pinned in `views.Views`; the "quirk" the docs laid at
Newt's Cape's door is taken out.

## 2026-12-13: mail put away as an Email page (branch email_transport)

A message put away from the In Box is a page with From, Date, To, CC and Subject
on lines of their own (`docs/comms/mail.md`, "A message put away").

## 2026-12-13: the Notepad's Email page (branch email_transport)

Email in the Notepad's New menu: To, From, CC and Subject lines over a ruled
page, which Mail fills its routing slip from (`comms/host/HostMailPaper.ns`;
`docs/comms/mail.md`, "The Notepad's Email page"; ctest
`host.NewtonMailPaper`). Found on the way: NewtonScript's variables are alike
whatever their case, so a local `Line` hides the slot `line`.

## 2026-12-13: receiving mail by IMAP (branch email_transport)

The In Box's Receive now takes an account's new mail by IMAP as well as POP,
for Gmail: the Inbox alone, opened to look only, so that nothing there is
marked read or deleted (`docs/comms/mail.md`, "Receiving"). `fakemail.py` has
an IMAP Inbox for the tests.

## 2026-12-13: the waiting mail over one connection (branch email_transport)

Send in the Out Box opened a connection for each message, and Comcast's
server takes 5 to 10 seconds to greet. An account's messages now go over
one (`HostMail.cpp`'s `Outgoing`; `docs/comms/mail.md`, "Several messages").
ctests `comms.HostMail*` send five at once, `host.NewtonMail` three from the
Out Box, `fakemail.py` saying which connection each came on.

The status slip says "Waiting for the mail server…" until the server has
greeted and taken the login, and only then "Sending…".

Its Stop button did nothing: the transport had only protoTransport's
`CancelRequest`, which shows "Canceling" and leaves the rest to the
transport. It now stops sending and receiving (`docs/comms/mail.md`,
"Stop").

## 2026-12-13: "Shutdown Newton" on the Extras Drawer's "i" button (branch shutdown_menu)

A third way to the shut down, beside the quick sheet's button and the Host
page's, at the owner's request.  It needs no change to the drawer: the ROM
adds a licensee's one item (`LicenseeInfoItem`) to that menu, and the host
gives it.  It asks first, then says "End Of Line" (`docs/host-lock-screen.md`,
"Shutting down"; ctest `host.NewtonShutDown.menu`).  Found on the way, not
looked into: centred text (`vjCenterH`) is drawn some 7 pixels right of the
middle of its view, whatever the font; the box places its text by its width.

## 2026-12-12: the Boox's handwriting engine as a second opinion (branch boox_myscript)

The tablet's own MyScript service can be asked from C++ with no Java
(`tools/android/hwrprobe`), off line, and read 140 of the owner's 154 words where
Rosetta read 128.  It is now a checkbox in Handwriting Recognition: each word
Rosetta has read is shown to it too and its readings go first; "Log handwriting"
records both.  `docs/recognition/boox-reader.md`.

A word Rosetta gives up on ("????", left as ink) is now the reader's where it reads
two letters or more.  `rosettacalls --calls --spacing n` measured what the spacing
slider does for words cut in two.  The pen's eraser, a button easily pressed
unnoticed on the Boox, writes as the pen does (Screen preferences; on until turned
off): its strokes had been dropped.

2026-12-14, merged with main: the ESP32's source list has `WordReader.cpp`, which
`RosRecognizer.cpp` asks for (`tools/tdeck/idf_sources.py`; `idf_check.py`).

## 2026-12-12: "the" read as "Me": a ROM quirk that was no bug (branch boox_note_c)

The first recording made with the pen log below: the owner's joined "th"
(the bar of the t and the h in one stroke) read as "Me".  Played through the
ROM's own engine the same strokes read better than on the host, and the
difference was one of our fixes of 2026-10-06, in the fragmenter's
`CheckXProjection`.  The ROM's behaviour is back, as a ROM QUIRK;
`docs/recognition/README.md`, "Cutting joined-up writing", has the figures.

## 2026-12-12: the clock through a suspend; the pen recorded on Android (branch boox_note_c)

The owner wrote three paragraphs on the Boox with "Log handwriting" on.  Only
the last six minutes of readings were still in logcat, and no strokes: Android
had no pen log.  The switch now records both in files a computer can copy
(`host/HostPenRecord.h`, ctest `host.PenRecord`; `docs/host-android.md`,
"Recording a session of writing").

The screenshots showed the Newton eight minutes slow: the host's clock stands
still while the tablet is suspended.  The real-time clock now counts the
suspends (`HostSuspendedNanoseconds`; `os600.kernel.RealTimeClock` has an
eight-minute one), as the MessagePad's own clock chip ran on through sleep.
The timers' clock is left as it was: moved on, a suspend would have been idle
time, and the Newton gone to sleep at the first touch.

## 2026-12-11: the microphone on Android; a volume slider that holds (branch boox_note_c)

The owner asked for a note with a recording in it on the Boox Note Mini C.
The ROM has it (the Notepad's New, Recording); the Android host had no
microphone.  `host/android/HostAudio.cpp` now records through AAudio, only
while the Newton does, and the user is asked for the permission from C++ the
first time (`docs/host-android.md`, "The microphone").  Tried by the owner over
four versions:

- The recordings were whole (74 seconds, nothing dropped) but barely heard:
  `host/AutoLevel.h` brings speech up.  They hissed: `host/NoiseCleaner.h`
  turns steady noise down.  Its first version did nothing on the tablet,
  having taken the noughts Android gives as the microphone starts for the
  noise; `test_AutoLevel` has that case.
- The volume slider, moved while a recording played, was undone a moment
  later: a ROM bug (each block is scheduled with the volume of when Play was
  tapped), fixed in `TSoundServer::VolumeChanged`; `test_PlaySound` pins both.
- The Newton's "Recording volume" was kept by the host sound driver and never
  applied; it is now a factor on the samples, by the ROM driver's table.
- The driver timed each input buffer from when the last one's interrupt was
  delivered, so a long recording ran late; it is timed from when it was full.

ctest `host.NewtonRecordNote` makes such a note through its own buttons.

2026-12-14, merged with main: `NoiseCleaner.h` has its own pi, as Windows has
no `M_PI` (found by `tools/host/wincheck.sh`; `sound.AutoLevel` builds it there).

## 2026-12-11: Ink Text's words whole again (branch boox_note_c)

With Ink Text on, every stroke became a word of its own, spaced out along the
line and not to be read.  A mis-port, on every host:
`StrokeCentral::DoneCurrentStroke` (0x00145f14) set the compress time to now,
where the ROM calls `TimeFromNow` with half a second (0x00145f54-64), so the
strokes waiting were closed the moment the next one ended.  ctest
`host.NewtonInkWords` writes "ton" with pauses of 100, 250, 400 and 1200 ms:
one ink word each for the first three, four for the last (before: four each
time).  "Log handwriting" now logs ink too (`NEWTON_TRACE_INKWORDS`).

## 2026-12-11: the tablet's battery on Android (branch boox_note_c)

The Newton took the Boox for a machine with no battery: Android closes
`/sys/class/power_supply` to applications.  `HostAndroidBattery` asks the
system's battery broadcast instead.  The first version still said "Adapter"
when the cable was pulled: the gauge looks every ten seconds, and the Boox
suspends the whole tablet three seconds after the last touch.  The host now
sends the ROM's own `'pwch` event on a change (`HostBatteryChanged`), from a
thread that looks once a second; `demo/power.ns` checks that the gauge is told
(`docs/host-android.md`, "The battery").

## 2026-12-11: the close box left whole by a scrolled list (branch boox_note_c)

On the Boox the Preferences have more panels than fit, and scrolling them
down cut the X box in two, its upper half moved up with the list.  A ROM bug:
`TView::GetFrontMask` counts only views with a fill (or a clipper, or filled
children) as in front, so a slide carried the close box along and drew over
where it was.  Fixed in `TAnimate::PostSetup`, for slides only
(`docs/views/README.md`).  ctests `host.NewtonPrefsScroll` (each scroll
compared with the slip drawn afresh) and `host.NewtonPrefsScrollRomBug`.

## 2026-12-11: the Boox Note Mini C (branch boox_note_c)

The Android app's first day on an ONYX Boox, all of it in
`docs/host-android.md`: sound through AAudio (`host/android/HostAudio.cpp`);
the Screen panel's sizes, the MessagePad's and 1x to 4x in half steps; a render
thread that waits to be told the display changed instead of comparing it 250
times a second (an idle 20 % of a core to 0.2 %); palm rejection, and "A finger
is the pen" to turn fingers off; the Newton's Rotate drawn sideways, and "Turn
with the tablet".  On Linux and macOS too, each task's host thread is named after
the task (`nt-newt`), so `top -H` tells them apart.

## 2026-12-12: receiving mail by POP, and a Subject line (branch email_transport)

The owner's first real mail went out from the desktop build and arrived,
with no subject: a note without a title has none to give. The slip now has
a Subject line (`docs/comms/mail.md`), and one left blank is taken from the
note's first line, as Apple's mail did.

The In Box's Receive now fetches new mail by POP, each message once, and
deletes nothing on the server. ctests `comms.MailMessage`, `comms.HostMail*`
and `host.NewtonMail`, against `fakemail.py`'s new mailbox
(`tools/mail/samples`, made up).

Found on the way:

- The Notepad (`autoPutawayEnabled`) takes a received Note out of the In Box
  as it arrives; a transport's `dontAutoPutAway: 'never` keeps it there.
- NewtonScript's `\n` is character 13: text from the host wants `\r`.
- A routing slip's `PrepareToSend` runs with the Send button as `self`, and
  `self.slot` does not look in parents: the slip is `base`. The first test
  called the slip itself and missed it; it now types and uses the button.

## 2026-12-04: sending mail from the In/Out Box (branch email_transport)

The owner asked for e-mail from the Newton, for a Comcast/Xfinity and a
Gmail account. It is an In/Out Box transport, not a change to the In/Out
Box: the ROM already has the `'mail` transport group, the Mail action,
e-mail addresses in Names and the address picker, all around its AOL
transport. The host's "Mail" transport (first called "Internet Mail") joins that group
(`comms/host/HostMail.ns`, made current the first time it starts). A
new engine (`comms/host/mail/HostMail.h`) speaks SMTP with TLS or
STARTTLS through the host's sockets and TLS, each sending on a thread.

- **Accounts** are kept in the transport's System soup entry and set in a
  Mail Prefs panel. A provider's servers are filled in from the address;
  Test checks the certificate and the login, and offers to trust a
  certificate the system does not know.
- **The password** is never shown again once saved. It is never put on
  the owner's card, which is beamed and printed; the ROM's AOL transport
  put it there.
- **Tools.** `tools/mail/fakemail.py` (SMTP, TLS or STARTTLS, a login, a
  Gmail-style refusal) and `tools/mail/mailcheck.py` (the message checked
  by Python's own parser).
- **Tests.** ctests `comms.HostMail`, `comms.HostMailTLS`/`StartTLS`/`Plain`,
  `host.NewtonMail` and `host.NewtonMail.check`.

Found on the way:

- protoTransport keeps its own `lastError` (the error code, set by
  `HandleError` just before `TranslateError`), which overwrote the
  transport's server message (now `mailError`).
- `to` is a reserved word in NewtonScript, so it cannot be a frame slot
  (the message's slots are `toList`, `ccList` and `bccList`).
- A `protoLabelPicker` in a routing slip needs `viewJustify` for a
  right-relative bound, or it has no width and is not drawn.
- `OpenPrefsTo` answers the Prefs slip, not the panel.
- A demo's source is read as Mac Roman: write `\u00E9\u`, never the
  character itself.
- Mail now shows in a note's Action menu, one row above Duplicate, so
  `walkthrough2.ns` taps Duplicate a row lower.
- The Prefs list showed only 12 rows at 320x480, which pushed Network
  Printers out of sight; `tapPrefsItem` now scrolls the list.
- The owner found the Mail panel too small and asked for every setting a
  mail program has. The settings are now in an account slip over the
  whole screen, with incoming (IMAP/POP) and outgoing (SMTP) servers. Each
  has a port, security (TLS/SSL, STARTTLS, none), a login method and its
  own user name and password. MD5 challenge-response (CRAM-MD5) is made;
  Kerberos, NTLM and client certificates are offered but NOT YET made.
  "Address" confused: it is now "Email address", with an example.
- Test now opens a window of its own that tries both servers, says what
  it is doing and how each ended, and stays until closed (the owner's
  idea). The incoming check logs in to IMAP or POP and out again;
  fakemail.py answers IMAP and POP logins for the tests.

**The reMarkable build has TLS now.** It is linked against the tablet's own
OpenSSL 3 (`tools/remarkable/openssl-arm64.sh`; `docs/host-remarkable.md`,
"TLS on the tablet"), which also gives the tablet ipps:// printers.
Receiving (IMAP) is next (`docs/next-steps.md`).

## 2026-12-04: a network printer that is not at its advertised path (branch printer_network)

The owner's Brother HL-2170W was found on the reMarkable Move (the
discovery's own mDNS question, run there by `test_HostDNSSD` with
`NEWTON_TEST_MDNS=1`), added in Network Printers, and printed nothing: "the
printer answered 404".  It advertises `rp=duerqxesz5090` and answers IPP at
`/ipp/duerqxesz5090`.  `HostIPPFindPath` now looks for an advertised
printer at its path and, when there is none there, at the usual ones
(`docs/print/README.md`, "A printer that is not where it says it is");
`ippprinter.py` gained `--advertise-path` and `--http-404` to play the
Brother; ctest `host.NewtonPrintWrongPath`.  Checking only advertised
printers keeps `host.NewtonIPPProblem`'s count of the printer's answers
as it was.  With the path found, the printer refused the job's format: it
takes only `application/vnd.hp-PCL` spelled so, and the host sent
`vnd.hp-pcl`.  The host now sends IANA's spelling;
`ippprinter.py --exact-formats` plays that part of the Brother too.  On
the Move, a note, a Dates day and a Names card then printed on the
Brother (four jobs, each successful-ok).  Then, at the owner's request: the
network chooser tells of PCL-only printers it cannot list (ctest
`host.NewtonPrintNetworkPCLOnly`), and each printer lookup writes what it
found to the log; both seen on the Move (the hint on the screen, the
lookup's lines in `newton.log`), and the Brother still printing.

## 2026-12-04: Rosetta against the ROM; SegmentWordXGap's size scaling (branch hwr_changes)

A way to compare the printing recogniser with the ROM's own code on the
same strokes: the host records the engine's calls (`NEWTON_ROSETTA_CALLS`,
`recognition/RosettaCalls.h`), `rosettacalls` plays them through the
reconstruction and `tools/newton-rom/analysis/rosettarom.py` through the ROM
in the Unicorn emulator, and `rosettacompare.py` sets the words side by
side (`--net`: the first stage that differs).  Getting the ROM to run
needed the FPA in `SegmentSetWordSpacing` emulated, ARMv4's rotating
unaligned `LDR` (the search's free list is read with one;
`docs/curiosities.md`) and `HLock` answering the block's address.

On the reMarkable "quick brown fox" session (28 words) it found
`SegmentWordXGap` missing the step that scales the pixel-gap statistics by
how big the writing has turned out (ROM 0x001d40d0-0x001d41cc): word-break
probabilities a little off, a column cost one point out, and "brown" read
as "brawn".  Fixed; all 28 words now match the ROM in every candidate and
score.  ctest `tools.RosettaCalls`.

## 2026-12-04: "the" read as "tke" - auto-add (branch hwr_changes)

The first session logged with "Log handwriting": "the" read as "tke" four
times in three sentences.  Replayed on the desktop over the session's
store copy it read the same.  A trace of each reading's kind of word
(`rosetta: ... kinds:`, new) showed "tke" as a personal-word-list word
after the first sentence: the uncorrected "Tke" had been auto-added, as the
ROM does by default (its `AddWordInfo` calls `AutoAdd`).  Not a
reconstruction fault.  (Wrong, found 2026-12-30: the ROM's `AddAutoAdd` adds
nothing while Rosetta is in use; ours had that test the wrong way round.)

## 2026-12-04: "Log handwriting" and a store per session (branch hwr_changes)

Looking into the user's recognition tests had wanted three things: the
store as it was before a session (to replay its pen exactly), what each
word was read as besides the text that went in, and which strokes made it.
The recognisers' three environment traces can now be switched together as
newton runs - the Developer panel's "Log handwriting" (`RecogTrace.h`,
`HostLogHandwriting`), ctest `host.NewtonDeveloperPanel` - and their word
lines carry the host's steady clock, which the reMarkable window logs at
the pen log's zero.  `tools/remarkable/package.py`'s `run.sh` copies the
store at each start beside the pen log (the last ten), and takes
`--scale`.

## 2026-12-04: Palm rejection on the reMarkable (branch hwr_changes)

The user's printing on the Move sometimes landed halfway down the note, and
the caret moved by itself.  Their sessions of 30 November and 4 December
were read off the tablet (notes, log, pen logs; a printed "The quick brown
Rx Jumped over the lazy dog", 8 of 9) and three minutes of the raw Marker
and touch devices were captured while they wrote.  Matched by time and
length to the pen log, two strokes were palm contacts taken for finger taps
while the Marker hovered: the old touch rule only waited for 800 ms without
a Marker contact.  `PalmGuard.h` adds the Marker's range and the contacts'
sizes and palm tool type (`docs/host-remarkable.md`, "Palm rejection");
`tools/host/rmtouch.py` judges both rules on a capture (old: 8 palm contacts
as the pen; new: none, and all 14 finger taps).  `host.PalmGuard` passes;
the reMarkable cross build links.

The same session's last run learnt the pen's map badly again (points 25
to 36 pixels out).  With the framebuffer the panel's own size, as on the
Move, the map is now the identity and kept (`PenFit.h`, `host.PenFit`):
the good maps learnt there were within a pixel of it.

On the tablet the palms were better, but no finger tap was the pen after
the first sentence, as already in the morning's session: the window's
count of AppLoad's touches never came back to zero (a release AppLoad did
not send).  It is now corrected from the touch device's contacts, and on
the tablet finger taps moved the caret before and after writing, with the
palm still kept out.

## 2026-11-29: Rosetta's pen directions (branch hwr_changes)

A user's printing on a reMarkable Paper Pro Move (v0.0.5) was read badly:
"raining" as "xaiaisg", "screen" as "rsrees", `s` and `n` the usual losers.
The recorded pen (`NEWTON_RM_PENLOG`) replayed on the desktop read as badly.
Every candidate for "raining" was a non-word, and the picture the net was
shown of an `n` was a good `n`.

The ROM's own code was run on the same strokes in an ARM emulator (Unicorn
over rom.bin), a stage at a time: `BPNetEvaluate` gave the host's outputs on
all 53 pieces of the sentence, `NetPatternizerCreateFromBP` and
`WordRecogNetSetInputs` the host's picture, aspect and stroke count - and
another `StrokePUD` on 45 of them.  `ApproxFixATan2Cycles` (0x001337d8)
took the sign of x where the ROM takes y's (0x001338b0, `cmp r4,#0`) in its
steep half, so a near-vertical step leaning the other way was read as going
backwards.  One line; all 53 pieces are then the ROM's.

Replayed, Printing, before and after: five of the user's sentences 16 and
26 of 29 words (two replays each); a sixth 5-6 and 10-11 of 16.  On the
tablet, different sentences each time: 10 of 18 words before, then 21 of 29
and 15 of 18.  What is left is mostly joined letters ("the", "work").

`test_NetPattern` has the four quadrants with the ROM's own values (it fails
on the old code).  Five tests had the misreadings as their expectations:
`recognition.WordRecog` and `recognition.CharBox` (a crossed upright is now
`+` 0xf400 and `t` 0xec00 and nothing else; the ROM's code says the same),
`host.NewtonJournal` ("ton tor", now "ton ton"), `host.NewtonReplayMetrics`
and `tools.ReplayMetrics` (Rosetta 4 of 5 first, was 3).  A partial ctest
run (433 tests, without the slowest and those that failed before): 426
passed, and the seven others are those five, updated and passing, and
`armcpu.NewtHack` and `host.NewtonWindowDrop`, which passed run again.
`tools.ReplayMetrics` failed once run beside `host.NewtonReplayMetrics` and
passed three times alone.

Also established, with nothing changed for it: a reMarkable build of this
branch made on Linux (zig 0.16.0) runs on a Move, at `--display 318x564
--scale 3` (954 x 1692: AppLoad shows it 1:1), and the Host page's Shut
down ends it (`docs/host-remarkable.md`, "The Paper Pro Move").  What the logs found wrong
and is still to do is in `docs/next-steps.md`, "The reMarkable's pen and
scroll arrows".

## 2026-12-11: every ctest passes on Linux, unseen and unheard (branch test_fixes)

The owner asked for the whole ctest to pass every time, and saw a test sit
in a window on the desktop and heard newton's start-up sound during a run.

- **No window, no sound.**  Every test now runs with `NEWTON_SILENT` (new:
  newton keeps off the loudspeaker and the microphone even with a window,
  `host/newton.cpp`) and, on X11 hosts, with `DISPLAY` unset, so newton runs
  headless (`src/CMakeLists.txt`'s `NewtonTestsQuiet`, which reaches a test
  added in any directory).  The three that want the X11 window
  (`host.NewtonWindowPen`, `host.NewtonWindowDrop`, `host.NewtonShutDown.window`)
  run on a private Xvfb of their own, `tools/host/xvfbrun.sh` (`-displayfd`,
  so parallel copies never meet; `NEWTON_TEST_XVFB`).  The window that sat on
  the desktop was `host.NewtonWindowDrop`, waiting 120 s for a drop that a
  busy desktop did not deliver; on Xvfb it passes in about a second.
- **758d4e62 (the card items) left three tests behind.**  It made the Names
  card view taller (`CardFaceItemsHeight`) and so the Cardfile package
  longer, which moved every package after it in the object file's extension
  by 0x474 bytes.  `packages.PackageManager` read a package at its ROM
  address, found something else there, took 7.9 MB for its size and ran off
  a buffer (a segfault with no output): it now finds the extension's packages
  by name (`ExtensionPackage`), checks their sizes against their headers, and
  its package-pipe check expects the ROM bug fixed by default (and the ROM's
  count with `NEWTON_ROM_BUGS=1`) - the fix of 2026-10-06 had not reached it.
  `host.NewtonHostPrinter`'s demo waited for the Names card at 40,206; it is
  at 40,172 now.  `host.NewtonROMFreeFidelity` lists the Names step as an
  expected difference, with its reason.
- **A host bug: a call made just after another was hung up at once.**
  `host.NewtonPhoneCall` failed now and then under load ("the second call:
  waited in vain"; 2-3 of 12 copies beside 8 CPU hogs, `stress.py`).  The cell
  tool polls the engine's events on a timer; the first call's end could still
  be waiting when the transport dialled the second, and the next poll handed
  the transport an on-hook it took for the new call's, so it hung up.  The tool
  now forgets what is left of the last call when one is dialled, keeping a
  ring (`THostCellTool::ForgetLastCall`).  12 of 12 after.
- `host.ROMSourceRoundTrip` passes but took 379 s on this machine (278 s
  elsewhere): TIMEOUT 300 -> 900.

## 2026-11-27: Card items - an application's data on a Names card

NewtonOS 2.x's own extension of Names (a view definition of type
`'editor` registered for the card's class: Add, All Info, the edit slip,
Find) is the system, as the owner chose; the host adds `RegCardItem` and,
a DEVIATION, items that say `showOnCard` shown under the business card
(romsrc's export18 and a taller card view, `CardFaceItemsHeight`).  Do not
disturb is the first item, in place of its Names status-bar button.  Found
on the way: an editor of its own views must say `stepAllocateContext: []`,
or `@8240` throws (`addPath`) when the slip is opened from a tap.
docs/names-card-items.md.

## 2026-11-27: Do not disturb lets repeated callers through

A second call from the same number within 3 minutes rings
(`DoNotDisturbHoldsCall`; a switch in the quick sheet's Options slip, on
by default).  The sheet's button, now Options, had its label off centre:
its viewJustify (vjParentRightH) had replaced protoTextButton's centring,
now kept beside it.  docs/host-do-not-disturb.md.

## 2026-11-27: Do not disturb's schedule, and Names' DND button

A Schedule button beside the quick sheet's switch: From and Until, every
day, acted on as each is crossed (a hand's change is not overruled until
the next), one delayed call for the next and a check at each unlock and
opening of the sheet; the summary at the end on the lock screen if it is
locked.  Names' status bar has a DND button (`RegAuxButton`) letting the
card shown through.  docs/host-do-not-disturb.md.  Found on the way: a
symbol keeps the spelling it was first made with (symbols ignore case) -
the schedule slip's slot `step`, made at boot, turned the profiler demo's
method `Step` into `step` in its report, and `host.NewtonScriptProfileReport`
(which compares names with case) failed; the slot is `delta` now.

## 2026-11-27: Do not disturb

A switch on the quick sheet (every host): while it is on, Phone declines
calls unseen (to voicemail) and lists them missed, Messages and Mesh file
what comes in unread with no beep or slip, and each is recorded; turned
off, a slip sums up what came in.  A Names card can be let through from
Phone's Contacts.  The setting and the record are kept in the user
configuration.  Global functions for any application
(`DoNotDisturbHolds`, `DoNotDisturbRecord`, ...).  Found on the way:
Recents sorted by the call's end time put the newest call last when the
network set the clock back - now by filing order.  ctests
`host.NewtonPhone.*`.  docs/host-do-not-disturb.md.

## 2026-11-27: Phone, in the Calls icon's place

The owner found calls cumbersome on the T-Decks (a Names card, Action,
Call, the routing slip, Place Call; Take Call on a small slip).  Phone
(`src/comms/host/HostPhone.ns`) is a modern phone application in the
Newton's type - Keypad, Recents, Contacts; a call screen with Mute, Keypad,
Speaker and End; Decline and Answer for a call coming in - over the ROM's
own Phone transport and Calls soup, taking the Extras drawer's Calls icon
where there is a cellular module (given back where there is none).  The
engine gained mute (`AT+CMUT`, `HostCellMute`; fakecell answers it).
ctests `host.NewtonPhone.*` at four screen sizes.  Not yet tried on a
board.  docs/host-tdeck-pro-phone.md, "Phone: the application".

## 2026-11-16: the T-Decks' console keeps a history

An error on the Max (-63007908 after a Names card's phone icon) came up
once and not again, and its trace went to a console nobody was capturing.
stdout and stderr are now streams that keep the console's last 32 KB in
PSRAM as well, and `!log` prints it (esp32main.cpp; src/host/esp32/README.md).
Tried on the Max: the boot's output and the REP's answers came back.

## 2026-11-16: the T-Deck Max rings

A call to the Max was heard as one beep a ring: the ROM's Phone transport
plays `funBeep` on each ring (it was written for a landline modem), and the
loudspeaker was switched to the A7682E only while dialling or connected.
The engine now tells the board the voice path is up while ringing too
(`SetCall`, HostCellular.cpp), and the module's own ring tone is heard.
Tried on the board with a call answered.  docs/host-tdeck-max.md.

## 2026-11-16: calls to the T-Deck Max never rang

The Phone transport was `'idle` with `'phoneAutoReceive` off: an endpoint
that failed to open at the start is shut down by the ROM while
`'Connecting`, which turns waiting for calls off and keeps it off.  The
cellular provider now starts listening itself and retries, the preference
put back (`HostCell.ns` `Listen`).  On the way: Place Call to a number
equal to the location's area code threw in `StripDigits` (ROM BUG, fixed;
`RomBugFixed()` now in `newtonscript` too).  docs/host-tdeck-pro-phone.md.

## 2026-11-16: "Error in AutoPutAway script" for a text on the T-Deck Max

A text arriving on the Max raised "Error in AutoPutAway script
Messages:host": the application's `Soup()` was `GetUnionSoup`, which is nil
while no store has a member of the soup.  `RegUnionSoup` makes none (the
first `AddToDefaultStore` does); on the desktop the empty union soup it made
stays cached in `gUnionSoups`, but on the Max it was no longer kept, so no
text could be stored.  Messages and Mesh now use `GetUnionSoupAlways`.
Proven on the board by patching the running application and putting the
stuck text away; why the Max drops the cached union soup is not yet known.

## 2026-11-15: "There is no dial tone." on a cellular call

A call from the board's Phone transport said "There is no dial tone." -
the ROM's reading of any dial its provider refused.  The host's cellular
engine queued requests while no module answered and refused all of them
once six had piled up; it now refuses at once then, refuses a dial until
the module is registered, and the transport says which of those it was
(`HostCellDialError`, DEVIATION in `MakeOutgoingDone`).  ctest
`host.NewtonPhoneCall` waits for registration and checks a refused dial's
message (docs/host-tdeck-pro-phone.md).

## 2026-11-05: the unistroke engine on the T-Deck

The owner noticed the T-Deck had no unistroke recogniser. It was there all
along, compiled and installed asleep: what the board lacked was
`HostInstallWordEngines`, which makes `HostWordEngines()`. `newton.cpp` calls it
and `DevicePreMain` never did, and since `host/HostWordEngines.cpp` is not in
`KEPT_IN_HOST` it was not even built. The letter-set box asks `GlobalFnExists`
first, so nothing failed: the slip just had two buttons. The board now embeds
and compiles it in `main/CMakeLists.txt`, as it does HostDeveloper.

Checked on the T-Deck Pro: the slip has the button at 240x320 with its example,
a tap on it puts 'UNIS' in use and survives a restart, and shift, h, e, l, l, o
drawn on a new note typed "Hello". Not checked: the T-Deck Max (the same image),
Setup's handwriting page at this size, and a real finger's strokes.

## 2026-11-04: Shut down on every host

Only the T-Deck Max could switch off, from its quick sheet, and nothing inside
the Newton could end a run on the other hosts. Now the Host preferences page has
**Shut down** everywhere, and the quick sheet's Power off is the same thing
under the same name (`docs/host-lock-screen.md`, "Shutting down"). It runs the
ROM's whole power off, so the applications are asked and told, and `FPowerOff`
calls the host's hook where the machine would sleep: newton's run ends, the Max
opens its BATFET as before, and the Pro, which had no off at all, goes into deep
sleep with its side button to wake it. Both boards tell the 4G module first.
Tried on both boards (the Max on its battery with `DevicePowerSet('battery,
true)`) and in a window on Windows; the reMarkable, Android, macOS and Linux run
code that is shared or already ends a run this way, and were not tried.

## 2026-11-04: beaming on the T-Deck boards

Beam on a Pro or Max said "Error -26005 encountered": the fix of 2026-09-30
(the IR port always there) went into `newton.cpp`, and the board boots through
`newtonmain.cpp`, so it had no IR services and no chip.  With those in, "Looking
for receiver..." and nothing on the network, the idle task spinning: a source
due answered a fresh `GetClock`, later than the now it is compared with on any
machine where the clock takes longer than a tick to read, so it was never
delivered (the IR chip, the serial chip, the fast timers; a desktop's reads
share a tick).  Then Wi-Fi power save, which lost a beam coming in and made one
going out four times slower, and IrDA addresses alike on two boards.  The LAN
medium now joins its group when a tool claims the port and is polled only while
one has it.  `docs/comms/README.md`, "Beaming over the network";
`tools/host/irlanwatch.py`, `demo/beam-lan-partner.ns`.  Checked both ways
between the Max and a desktop and between the Max and the Pro, from the consoles
(the transport's requests); the owner beamed a note from the Pro to the Max by
hand.

## 2026-11-04: the T-Deck Max

The owner's new board, on one image with the Pro's: `tdeck_board.cpp` finds
which it is by the XL9555 at 0x20, and the drivers take the lines that differ
from it. It booted on the first flash. New on the board: its touch chip's
protocol, the three touch keys as the ROM's scroll and Overview buttons, sound
through the ES8311 (the first ESP32 sound driver: `tdeck_audio.cpp`), frontlight
and motor. `!sound` measures the sound path with nobody listening, and found
what no listener would have until they recorded something: ESP-IDF's receive
channel delivering 43200 samples a second, both slots of each frame. LilyGO's
pin map has the I2S data pins backwards. The side button is not visible to the
ESP32-S3: it is the charger's power-on, so the quick sheet gained Power off,
tried on battery, and the side button starts the board again. All of it, and
what is not tried: `docs/host-tdeck-max.md`.

## 2026-11-02: the Newton no longer looks every 10 ms

`NEWTON_TRACE_IDLE`'s new kernel line found a timer every 10 ms: the host's
keyboard task (and on the T-Deck Pro its console task) looked for keys every
10 ms, which was also all that bounded a key's or a tap's wait. Now the idle
task's sleep is cut short by a host thread (`HostIdleWake`,
`hal/host/HostIdleWait.h`) and the two tasks wait on a kick
(`os600/user/host/HostKick.h`: an interrupt source that sends the task a word
with `SendForInterrupt`). With a window open the desktop waits 2 times a
second (94 before); the T-Deck Pro goes idle 11 times a second (95); the
reMarkable under AppLoad, 0.04 s of CPU in 20 s and ~14 switches a second
(0.25 s and ~299). Found on
the way: a source due "at once" must answer time nought - the clock read in
its deadline is later than the now it is compared with, so the kick was never
sent (the T-Deck's keys stopped until that was fixed; the power switch's
deadline changed the same way). And the machine's sleep now locking the
screen broke `host.NewtonAlignPen`'s tap after its sleep: it unlocks first.
docs/host-runtime.md, "The idle task's wait".

## 2026-11-02: the reMarkable's window waits for the Newton to draw

Measured on the tablet (`tools/remarkable/rmthreads.sh`): its build of
2026-10-14 spun on the idle bug fixed 2026-11-01, and under AppLoad the
window's 30 Hz comparison of the whole display took 18% of a core with
nothing changing. The window now waits: `HostWindowScreenChanged`
(`host/HostWindow.h`, newton handing it the screen driver's
`gHostScreenChanged`) wakes its poll through a pipe, and it looks at the
display only once the Newton has drawn. Idle under AppLoad, 0.25 s of CPU
in 20 s (3.95 s before); the rest is the Newton's own idle task, waking
190 times a second. docs/host-remarkable.md, "Battery life".

## 2026-11-02: the Host page's Auto-lock gone: Prefs' Sleep time locks

The owner's call: Prefs already has a Sleep time, so the Host page's
Auto-lock (and `HostSetAutoLock`, `HostAutoLockSeconds`, the lock screen's
watch) is taken out, and the machine's own sleep locks the screen first on
every host (the lock screen's power-off function), not only where the
machine sleeps while locked. Ctest `host.NewtonLockScreen` now sleeps the
machine by the idle timer and finds the screen locked; the Host settings
test no longer keeps an auto-lock.

## 2026-11-02: the T-Deck Pro's Newton sleeps while the screen is locked

The ROM's sleep, which never happened on the board (no window, so
`PlatformPowerOffSystem` came straight back): now the lock puts the Newton
to sleep once drawn, the machine's own sleep (the power switch - the BOOT
button - and the idle timer) locks the screen first through a power-off
function, the e-paper keeps the lock screen (`gHostScreenKeepsPicture`), a
key, a tap, a text, a call or a mesh message wakes it (the engines' news as
the serial port's ring line: the ROM sleeps again 45 s later), and woken
while locked it sleeps again after 20 s alone. Asleep the Newton's task
waits on the device's wait (`gHostSleepWait`), not a 10 ms look. 46 mA
locked on battery (54 awake); `powermeter.py --locked`. Found on the way:
a wake left the locked re-sleep counting from before the sleep, so a tap
put it straight back to sleep. docs/host-lock-screen.md, "Sleep".

## 2026-11-02: the T-Deck Pro's GPS bursts shortened

`tdeck_gps.cpp`: the receiver told to send only GGA and RMC unless a Newton
application reads its serial port (UBX-CFG-VALSET); the reader waits for a
burst's first edge between bursts instead of 20 ms slices, and ends a burst
after 15 ms of quiet. The GPS's lock 5% of the time (27%); 54 mA on battery
with everything on (59). Found on the way: the boot's profiler keeps the
chip awake for 150 s after a boot, so measure after that.

## 2026-11-02: the T-Deck Pro's panel and mesh tasks wait for work

The console's `!tasks` (FreeRTOS's run-time stats) found the panel's task
at 11% of core 0 and the mesh's at 6.4% with nothing happening. The panel
now waits for the host's screen driver to say its grays changed
(`gHostScreenChanged`, `hal/host/HostScreen.h`) rather than converting and
comparing the screen every 50 ms; the mesh engine takes a host's wait and
wake (`HostMeshPlatform`), the T-Deck's a task notification given by
requests and the radio's DIO1 interrupt, and waits 50 ms when it has
nothing to send rather than 5. 59 mA on battery with everything on (73
before). docs/host-tdeck-pro.md, "Battery life".

## 2026-11-02: the T-Deck Pro's touch panel and keyboard by interrupt

`src/host/esp32/main/tdeck_input.cpp`: the touch panel's INT (GPIO 12) and
the keyboard's (GPIO 15) wake the chip and the input task in place of its
10 ms poll; the touch panel read every 10 ms only while a finger is down.
73 mA on battery with everything on (76 before). `!pm` counts the
interrupts. docs/host-tdeck-pro.md, "Battery life".

## 2026-11-02: the T-Deck Pro's GPS lets the chip sleep

`src/host/esp32/main/tdeck_gps.cpp`: the receiver's first edge of each
once-a-second burst wakes the chip (a GPIO wake-up on its RX pin) and an
interrupt holds it awake until the burst has ended; kept awake only while
a Newton application reads the GPS's serial port. On battery with
everything on, 76 mA (72 with the GPS off); no sentence lost across 4,539
light sleeps. `!pm` counts the GPS's bursts and sentences.
docs/host-tdeck-pro.md, "Battery life".

## 2026-11-01: the T-Deck Pro's WiFi in max-modem power save

`src/host/esp32/main/tdeck_wifi.cpp` starts the WiFi in ESP-IDF's max
modem: 77 mA on battery against 86 with its default (GPS off, the rest
on), pings 428 ms on average. docs/host-tdeck-pro.md, "Battery life".

## 2026-11-01: the T-Deck Pro's 4G module sleeps

`src/host/esp32/main/tdeck_modem.cpp`: `AT+CSCLK=1` at the end of the
engine's setup (`HostCellularLink`'s new `setup`), DTR (GPIO 8) low while
the engine talks to the module and high after half a second's quiet, RI
(GPIO 7) a wake-up from light sleep. On battery with the GPS off, 88 mA
with the module asleep against 80 with it off; a text sent to the board
asleep was on its display in under 3 s. On the way: the board's USB
died on the cable once the 4G no longer kept the chip awake - ESP-IDF's
connection monitor let light sleep happen (its lock let go 2,107 times in
ten minutes) - so the chip is now kept awake while the USB gives power,
and after `--usb-away` until the next let-go. The console's `!pm` shows
the keepers and ESP-IDF's power profile. docs/host-tdeck-pro.md,
"Battery life".

## 2026-11-01: power management on the T-Deck Pro

`src/host/esp32/main/tdeck_power.cpp`: ESP-IDF's frequency scaling (80 MHz
unless the Newton runs - `hal/host/Host.h`'s new `gHostIdleHook` - or a
driver works) and automatic light sleep, held off while the USB console is
connected or the GPS or 4G module is powered; ESP-IDF's GPIO isolation in
sleep switched off (it would have cut the radios' power).
`powermeter.py --usb-away` measures with the USB let go
(`DevicePowerSet('usbAway, S)`; the board restarts if the computer does not
find it again - the first try, with the tool still holding the port, never
came back and needed the reset button). 113 mA without light sleep, 70 with
it (GPS and 4G off); every radio off, 63. `DevicePowerSet`'s names are now
compared without case: `'sleep` arrived as the ROM's symbol `Sleep`.
docs/host-tdeck-pro.md, "Battery life".

## 2026-11-01: the notebook idled every 6.5 ms for nothing

Profiling the T-Deck Pro at rest (`tools/tdeck/profile.py`) found core 1
waiting 0.5% of the time: the NewtonScript event loop ran without pause.
`NEWTON_TRACE_IDLE` (new: each world's loop waking, each view idler, each
notebook idle - `tools/host/README.md`) showed `TNotebook::Idle` running
150 times a second with no view wanting an idle for 20 s and the recogniser
wanting none.  The reconstruction's `TNotebook::Idle` passed `IdleViews`'s
answer to `UpdateNextIdleTime`, which only ever brings the time forward;
the ROM (0x00146478) has `IdleViews` answer straight into `fNextIdleTime`
(`add r0, r4, #4` as the result's slot), forgetting the old time.  Once the
next idle time had passed it stayed passed: `NeedsIdle` always true,
`TNotebook::Run` doing its ten passes and the idle timer re-armed for a
millisecond, forever.  Fixed as the ROM has it: an idle desktop `newton`
went from 1.23 s of CPU in 20 s to 0.02 s, the board's Newton from 11% to
93% idle, its draw on the cable from 129 to 110 mA.

## 2026-11-01: what the T-Deck Pro draws, measured

The owner found the board's battery did not last.
`tools/tdeck/powermeter.py` measures it with the board's own fuel gauge
(`DevicePower()`, sampled by the firmware once a second), the charger's
input cut (`DevicePowerSet('battery, true)`, the BQ25896's EN_HIZ) so that
the board runs from its battery while still on USB, switching one thing off
after another (`DevicePowerSet` also has the keyboard light, the WiFi and
its power save). 130 mA as found, 100 mA with every radio off: the board
itself, the ESP32-S3 never sleeping, is most of it; the 4G module 24 mA;
the LoRa radio draws 10 mA *more* switched off (its lines likely driving
the unpowered chip). docs/host-tdeck-pro.md, "Battery life".

## 2026-10-25: an Android host (the Viwoods AiPaper Mini)

`newton` builds for Android (arm64, NDK r27+, `src/cmake/android-ndk.cmake`)
as `libnewton.so`, a NativeActivity's library: `host/android/` holds the
entry point (`AndroidMain.cpp`) and the host window (`HostWindow.cpp`, an
`ANativeWindow` drawn only when the display changed, the stylus or a finger
as the pen), and `tools/android/build_apk.py` packs the APK with the SDK's own
tools.  bionic has no `pthread_tryjoin_np` (`TaskRuntime.cpp`).  It builds
and signs; it has not been run on a device (docs/host-android.md).
## 2026-11-01: Windows releases that run on any x86-64 CPU

A user's Celeron laptop ran none of the Windows releases (001-004): newton
opened and closed at once, leaving a crash dump.  zig with no target built for
the runner's CPU, and the binary had AVX, AVX2, AVX-512, BMI2 and F16C
instructions from start-up on.  `zig-toolchain.cmake` now gives a native build
`-mcpu=baseline` (`ZIG_CPU`), and the `windows` job checks newton and
newtonscript with the new `tools/ci/cpuscan.py` (`docs/releases.md`).

## 2026-10-31: romsrc/ commented, and its numbers named by hand

The owner asked for the NewtonScript in romsrc/ to be commented and its
magic numbers named while at it.  The tree builds the same object file,
byte for byte, after every change (checked after each batch of edits and
on the merged tree; the full ctest suite passes).

- **Comments.**  21,400 comment lines in 1,221 files: every file opens
  with what its object is and what uses it, every function (7,548; 74 are
  covered only by a comment on their group, `romsrc_comments.py`) says
  when it is called, what it takes and what it gives back, with notes on
  the logic that is not plain.  They were written from the code, the
  Newton Programmer's Guide and Reference (`documentation/`) and `src/`;
  `romsrc/README.md` "Comments and constants" gives the rules.
- **Numbers.**  About 1,900 more named, only where Apple names them and
  only where the meaning there is certain: `Notify(kNotifyAlert, ...)`
  (some 300), viewJustify sums with `oneLineOnly` (some 400), GetPoint's
  selectors, the Dates repeat types and day bits, `kForever`, transfer
  modes, view effects, the gesture codes, option opcodes, keyboard
  modifiers, Gestalt selectors, dictionary ids, text flags and error
  codes.  124 constants were added to `constants.tsv`, each section citing
  its source.  A number with no Apple name keeps it and gets a comment.
- **The constant that was wrong twice.**  `oneLineOnly` is 0x800000 and
  `noLineLimits` 0 (the Guide's Table 3-1; the Reference's table is out of
  line in its text, which pairs oneLineOnly with 0x1000000, `oneWordOnly`).
  One helper took the Reference's; another caught it.  A wrong value for a
  name still builds the same while it is used for the right number, so
  only reading catches it.  `src/views/TextView.h` has `vjNoLineLimits =
  0x01000000`, which is not the Guide's value (next-steps).
- **A tool pitfall.**  An editor that writes `$ﰋ` as the character
  itself leaves a function that does not compile; comments are kept ASCII
  and an added line with a character outside it is suspect.
- **79 places that look like ROM bugs** are marked `looks like a ROM bug:`
  and left as they are, among them `protoRepeatView.daysInMonth` (February
  has 29 days only in years divisible by 400), `protoRoutingFormat.ParseCursor`
  (`if (error := -10617)` assigns), `GetDialinNetwork` reading the
  misspelt `DialinNetworkRegsitry`, `MakeModemOption` sending a fixed
  blind-dial delay, `printerChooserButton.nbpString` testing a misspelt
  `npbType`, `viewRoot.Reopen` testing left where top was meant.  `git grep
  -n "looks like a ROM bug" -- romsrc` lists them.
- Curiosities: the World Clock's Area 51, a backup dated Black Tuesday,
  `d_invertrect` in ROT13.

## 2026-10-31: romsrc/'s functions - numbers by name, arguments and locals named

The owner asked next for the functions' numbers by name and their
arguments named.  `tools/newton-rom/analysis/naturalcode.py` rewrote the
tree's function source in place; it builds the same object file.

- **Numbers.**  `constants.tsv` gained the error codes: the DDK headers'
  `#define`s and enums evaluated (`naturalize.py`'s `header_values`), then
  the reconstruction's (`src/frames/NSErrors.h` names NewtonScript's own,
  which the DDK has no header for).  478 numbers in functions are named:
  a view's slot (`viewJustify:`, `.viewFont :=`, `SetValue(v, 'viewFlags,
  ...)`) and an error code given to a throw or error function or put in or
  compared with an `error` slot.  Not every number in the codes' range is
  one: -21600 and -10800 are time zones' offsets, and -10800 is also
  `kError_DMA_Base`.  The builder makes each name its number before
  compiling, and a sum of names that is a whole operand one number
  (`romsrc.py`'s `code_with_constants`).
- **Names.**  The compiler keeps none (`dbgNoVarNames`), so any name will
  do - provided it is no word the function uses as a variable (a free
  variable would be captured) and the function's argument frame stays
  under 21 slots: past 20 the host's compiler, as the ROM's, keeps the
  map sorted (`AddSlot`), so a name decides a variable's place - found
  when Handwriting's `wordExample.drawExampleScript`, grown by the host's
  engines, compiled to `c2a4` where it had `c2a3`.  6,786 were named after
  a script's signature or a local's first value (the last step of a chain:
  a slot, a call less its verb, the one symbol a getter is given), then
  2,167 arguments after what their function's calls pass, in four rounds
  as names spread.  About 40% of the uses are still `a1`, `l1`.
- `CODE_TOKEN` has numbers; ctest `tools.ROMSourceNotation` checks the
  constants' substitution.

## 2026-10-31: romsrc/ in its natural form

The owner asked for the NewtonScript source the default boot is built
from to read more naturally, to help with customising it later; they
chose all four of: functions in their frames, real names, constants by
name, and a directory per kind of thing, and let the tree stop building
the ROM's bytes (the tag `romsrc-rom` keeps the proof).  It did not need
to: `tools/newton-rom/analysis/naturalize.py` rewrote the tree once and
the result builds the same object file byte for byte.

- **Functions in their frames.**  The 5,482 files of `functions/` (and
  the part trees') are gone: each is written where it is used,
  `slot: func(...) begin ... end`, or `compile(constants: {...}, options:
  "...", source)` for the records with constants of their own, compiler
  options or a value rather than a func.  The Reader takes NewtonScript
  to the end of its expression (`code_extent`); comments are kept.  Five
  function files no definition used (functions `same()` takes from the
  ones that share them) went with the directory.
- **Names.**  857 of the 873 magic pointers are named by the ROM's
  R-constants that are magic pointers (`ROMConstants.cpp`), spelt as the
  ROM spells them - only 110 are - or cut into the words of the ROM's
  and the DDK headers' camel-case names (`protoperiodicalarmeditor` ->
  `protoPeriodicAlarmEditor`; the ROM itself spells one
  `ProToadDressPicker`, so a spelling that starts with a capital where
  the name does not is not taken).  The R-constants name 170 more; the
  rest take a name from what they say of themselves (`preallocatedContext`,
  `symbol`, a string's words) or what holds them, an export with neither
  its index in the export table (`export27`).  `@name` works in the
  objects and in functions (`magic.tsv`'s object, or its other names).
  `renames.tsv` keeps every old name; `romsrc.py rename` renames one,
  layout, magic table and `@`s included (a definition's name is how the
  layout knows it).
- **Constants.**  1,552 integers of `viewFlags`, `viewJustify`,
  `viewFormat`, `viewClass` and font slots are sums of `constants.tsv`'s
  (from `views/ViewFlags.h`, and `tsSystem + tsSize(9) + tsBold` for the
  packed font specs), where the number is exactly such a sum.
- **Files.**  A file per root object and what only it reaches (a
  dominator tree over the definitions), in `objects/apps|protos|newtapp|
  canonical|slips|views|pictures|sounds|soups|recognition|system/`;
  `values.ns`, and `shared/` for what several roots reach.
- **The builder** reads both forms; two changes made the proof
  possible: the objects new to the layout are ordered by their
  definition's address in the layout rather than their path's text, and
  the maps it makes are numbered in that order - both had followed the
  names.  Ctest `tools.ROMSourceNotation`; `newtonstore.py`, edit-test,
  the font and table tests read `objects/`'s subdirectories and a
  definition written a slot to a line.

## 2026-10-25: the Host page opened on the T-Deck Pro again (a Screen page)

The owner's report: on the T-Deck the Prefs Host page did not work.  A tap
on it printed "exception in a unit handler: evt.ex (-8505)" and nothing
opened: -8505 is `kViewErrNoViewBounds`.  The ROM's Prefs open every panel
through `OpenPrefsTo` in a slip whose template has `viewBounds: nil` (set
on the context afterwards); the floater's base proto (@132) removes
`viewBounds` at setup when the slip's box is off the application area, so
the template's nil is all that is left.  The T-Deck's page, with the
e-paper settings, was 292 pixels on a 320-pixel screen already (broken
before Auto-lock), 314 with it.  Reproduced on the desktop at 240x320 by
padding the page.  Fixed on our side (`HostSettings.ns`): the screen's
settings on a **Screen** page of their own and any page too tall for the
application area either way up split in two - the T-Deck's pages are now
182 pixels each, checked on the board (Host with Auto-lock's picker,
Screen with the panel's clean-ups).  Ctest `host.NewtonHostPages`;
`docs/host-settings.md`, "Two pages".

## 2026-10-25: the lock screen on every host - auto-lock and notifications

The owner's ask: an optional time-based auto-lock, and a section of the
lock screen where applications can leave notifications while it is
locked, as an interface any application can use, with Messages and Mesh
using it.  The T-Deck Pro's lock screen (`host/HostQuickSheet.ns`) is now
installed on every host (`--quick-sheet` is still taken and does nothing),
before the Host page, which gains **Auto-lock** (Never, or 1, 2, 5, 10 or
30 minutes; kept like its other settings).  The host counts the user's pen
samples and keys (`HostNoteUserActivity`, `hal/host/HostPower.h`, called
from the tablet's and the keyboard's entry points) and the lock screen
watches the count.  The interface is a set of global functions -
`ScreenLockIsLocked`, `ScreenLockNow`, `ScreenLockNotify`,
`ScreenLockWithdraw`, `ScreenLockNotifications`, `RegScreenLockChange`,
`UnRegScreenLockChange` (not `LockScreen...`: the ROM's `LockScreen` is
QuickDraw's) - and a notification is a frame with a key (the same key
replaces it), a title, a text and `Opened`/`Unlocked` methods sent at the
unlock (tapped on the lock screen, or not).  Messages and Mesh leave their
alert there while the screen is locked and do not mark what came read
until the unlock.  `docs/host-lock-screen.md`; ctest
`host.NewtonLockScreen`, locked steps in `host.NewtonMessages.*`/
`host.NewtonMesh.*`, the setting kept in `host.NewtonHostSettings.*`.

## 2026-10-25: the internal store in the user's own directory by default

`newton` run in a window with no `--store` kept the machine in memory
only, so everything done on it was lost at the end of the run.  It now
keeps it in the user's own directory (`host/HostAppDefaults.h`'s
`HostDefaultStoreFile`, the directory made when it is not there):
`%LOCALAPPDATA%\Newton\Internal.store` on Windows
(`C:\Users\<user>\AppData\Local\Newton`), `~/.local/newton/Internal.store`
on Linux and macOS, with the Host page's settings and the mesh node's
files beside it as beside any store.  A `--headless` run - the ctests, the
scripts - still keeps it in memory, so that no test touches the user's
machine; `--store none` does the same for a windowed run (given to the two
windowed ctests that had no store, `host.NewtonWindowDrop` and
`host.NewtonWindowShows`).  Newton.app no longer adds its own
`--store` in Application Support: it finds the same `~/.local/newton`
store a shell's newton does (`docs/host-macos.md`).

## 2026-10-25: a user's report from Linux (keys, Setup, Time Zones, volume, rotation, calibration)

A user of the 0.1-0.3 releases on Debian (X11, an Orbit trackball, Mac
and PC keyboards) reported nine oddities.  What each turned out to be:

- **Keys missing on X11** (`` ` - = [ ] ; ' \ ``): the X11 window mapped
  only letters, digits and `, . /` to virtual keys
  (`host/x11/HostWindow.cpp`'s `VirtualKeyForKeySym`); the rest of the US
  layout's VK_OEM keys, F11/F12 (backlight, power) are mapped now.
- **The keypad gave only Enter**: no host mapped VK_NUMPAD0.. or the
  operators.  The ROM's key maps have the ADB keypad's codes (65-92: the
  US `kchr` gives `0-9 . * + - / =`), so `HostKeyCodeForVirtualKey` sends
  those, and the X11 window reads a keypad key's digit while Num Lock is
  on (its navigation key otherwise); the Mac window's keypad goes the same
  way instead of as the top row's digits.
- **Setup's first letter small** whatever Shift said: the first key
  connects the keyboard, and connecting clears the hard key map
  (`TRootView::RealDoCommand`, as the ROM's does), so the Shift held as
  that first key was forgotten.  The host's keyboard tool now says the
  keyboard is connected just before its first key, as a Newton keyboard's
  driver does when it is plugged in (`host/HostKeyboard.cpp`).
- **Time Zones' scroll arrows ran to the end of the list**: the arrow
  proto's click loop (`romsrc/functions/obj_6479ad.viewClickScript.ns`,
  ROM 0x440bc9) scrolls until the pen comes up with no pacing of its own;
  the SA-110's slowness made a tap one step, the host did ~400 in a tap.
  Paced (DEVIATION: a first step, a third of a second, then a step a
  tenth); ctest `host.NewtonScrollArrow` (`demo/scrollarrow.ns`).
- **The volume slider changed nothing**: `PMainSoundDriver::OutputVolume`
  kept the decibels and nothing applied them (the ROM's Cirrus driver sets
  the codec's attenuation).  The host's driver scales the samples it hands
  the backend (DEVIATION, `hal/host/HostSoundDriver.cpp`);
  `sound.PlaySound` checks volume 1 comes out at an eighth.  The desktop's
  volume keys stay the desktop's: the Newton's volume is its own.
- **Rotation sheared the screen and looped Align Pen**: no desktop window
  followed the display's turn (only the reMarkable's did), so a 480-wide
  screen was read 320 a row and the calibration targets were never met.
  The X11, Windows and macOS windows read `HostWindowDisplayShape` as they
  refresh and take the turned size.  The calibration screen once after a
  turn is the ROM's own (`VerifyCalibration`).
- **A store needed per screen size**: the reset of a store's calibration
  when the display's longer side changes (`HostSettingsNoteDisplay`) ran
  only on the reMarkable; it runs on every host now, windowed or not.  The
  user's data was never out of reach - only the pen was scaled wrong.
- **A tap needs holding longer**: not found in the host.  The pen is
  sampled at the ROM's 80 a second; the ROM's calibration wants 20 steady
  readings (~250 ms) per target on the MP2100 too, and a quick tap's
  caret is placed only after the double-tap interval (~0.5 s,
  `ParagraphView.cpp`).  One host suspect, unconfirmed: the X11 window
  converted and sent every frame before reading its events, so on a slow
  server a click's press and release could be read together; it now
  redraws only when the display has changed (or on Expose).
- In passing: `TInker::GetRawPoint` drew the stylus-up picture where the
  ROM draws stylus-down and the other way round (ROM 0x217c2c).

## 2026-10-17: macOS - Newton.app, a fat binary

The first build on a Mac (Apple silicon, macOS 26, Xcode's clang); the
owner asked for newton as a fat-binary application bundle, signed ad hoc,
identifier `com.matthiasm.newton-re`, opening `.nspkg` packages.  The
record is `docs/host-macos.md`.

- Two things kept it from building or booting: IOKit's `MacTypes.h`
  against the DDK's types in `HostBattery.cpp` (now
  `power/host/iokit/HostBatteryIOKit.cpp`, a library without the Newton
  include paths), and **`GenericSWI`**: declared `(...)` in the DDK,
  defined `(ULong selector, ...)` - Apple's arm64 passes every variadic
  argument on the stack, so the stub read its selector from an empty
  register and the boot fell over in `TTask::Init`.  The declaration names
  the selector now (`sync_ddk_headers.py`).  An `int` handed to a variadic
  that reads `ULong` is the same hazard: `UserEnvironment.cpp`'s
  AddDomainToEnvironment flags are cast, `TUSemaphoreOpList::Init` reads
  32-bit words.
- Host bugs that only macOS's allocator and AddressSanitizer showed: an
  `armcpu` exception named by a buffer in the native world that the
  cleanup had deleted (`LastingExceptionName`; `armcpu.PackageNativeCPU`
  failed on macOS); `TCardServer::MainConstructor`'s `LockPtr` on a socket
  made by the host's `operator new`, reading a heap header before a block
  that has none (DEVIATION, left out); `OsBoot`'s boot task outliving its
  environment on the stack at the end of a run; and **`StartTaskThread`
  handing `pthread_create` a field of the `TaskThread` the new thread
  deletes** - macOS stores the id after the thread has started, so under
  load (`ctest -j8`) it wrote into a freed block and the allocator stopped
  newton at the next `new TaskThread`.
- `host/cocoa/HostWindow.mm`: AppKit on the main thread, the machine on a
  thread of its own (`HostWindowRunMachine` in `HostWindow.h`, a plain call
  on the other hosts); the display an indexed-colour `CGImage` scaled
  nearest-neighbour, the pen in eighths of a pixel, Mac key codes being
  ADB codes, drops, Install Package, Quit.  `NEWTON_WINDOW_SNAPSHOT` and
  ctests `host.NewtonWindowShows(.compare)`: the window shows the OS's
  screen byte for byte.
- `host/coreaudio/HostAudio.cpp`: audio queues; the microphone started by
  the first record, so macOS asks for it when the Newton records.
- `Newton.app` (target `newton_app`): the program, `Info.plist`, the
  object file in `Resources` (looked for there), an icon from the ROM's
  `smallLogoBitmap` (`tools/host/macicon.py`), `codesign -s -`;
  `HostAppDefaults.h` gives it a directory and a log in the user's Library
  when the Finder opens it; a restart replaces the process.  `.nspkg` is
  newton-framework's type (NewtPlay exports it), imported rather than
  declared again.  ctests `host.NewtonApp`, `host.NewtonAppSigned`.
- A fat build (`-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"`) builds as it
  is but for OpenSSL (Homebrew's is one architecture: not looked for);
  `host.NewtonRosetta` boots the Intel half.

## 2026-10-16: The T-Deck Pro's quick sheet and lock screen

The owner asked for lilyphone1's way of locking the screen on the T-Deck:
a sheet pulled down from the top of the screen with a lock and the
radios' power switches, and a full-screen lock with a slider to unlock.

- `host/HostQuickSheet.ns` (embedded, evaluated by `HostInstallQuickSheet`):
  the sheet - "Lock screen" and a checkbox for each of the 4G module, the
  GPS (the Host panel's `cellPower`/`gpsPower`) and the LoRa radio
  (`HostMeshSetPower`), each only where the board can switch it - and the
  lock screen: the time and date, and a slider drawn by its own
  viewDrawScript whose knob must be dragged from the left end (the ROM's
  protoSlider, @212, takes a value from wherever the pen lands, so a tap
  at the end would unlock).  `HostScreenLocked` tells the host.
- `tdeck_input.cpp`: a finger landing in the top 14 px held back until it
  is a pull (40 px down), a tap, or the pen's (sideways, or held still);
  the keyboard's presses dropped and its light off while locked.
  `newtonmain.cpp` forwards a pull to the newt world.
- Desktop: `newton --quick-sheet`, ctest `host.NewtonQuickSheet`
  (`demo/quicksheet.ns`).  Checked on the board: the sheet lists all three
  switches, the sheet and the lock screen drawn on the panel (`!shot`).
- Found on the way: a template opened with `:Open()` and `vVisible` already
  in its viewFlags is never drawn - `TView::Show` returns at once for a
  visible view, as the ROM's does (the ROM's floaters' templates leave it
  out: 580).

## 2026-10-15: The unreferenced functions

The owner asked for the 28 functions nothing in the ROM refers to (and
not public) too; the category is empty: coverage 19312 citations, 13336
of 16671 functions (80.0%), 88.8% of the code; 490 ctests.  Each was
checked again for callers (`callgraph.py --callers` and a scan of
`rom.bin` for a word or branch aimed at it) and is called by its area's
test.

- frames: `TRefStackReleaseProc`/`TRefStructStackReleaseProc`,
  `UnsafeArrayLength`, `IsRichCString` (and `GetCStringFormat`, from
  "other"), `CToPString`/`MakeStringPtr`/`MakeStringHandle`,
  `ShutDownUnicode`.
- stores and packages: `DeleteLargeObject`, `AdjustSoupsSignatures`
  (empty), `CMPExportListSourceComparer::TestItem` (no vtable refers to
  it).
- qd: `InverseScale`, `SetScreenSize` (empty); comms: `TDocker::WriteString`
  (DEVIATION: big-endian characters, as `WriteNewtonName`).
- views: `GetLastClipper`, `HitsOldHilitedInk`, `TEditView::HandleInk` and
  `BoundsOverlapsGraphics`, and the paragraph view's older layout helpers
  (`WordFitsAtEndOfLine`, `CountTabStops`, `FindLineContainingRect`,
  `ValidateCaretPoint`, `IsBullet`, `FindEndOfWord`, `ContainsTabsOrCRs`;
  empty: `SimpleOffset`, `PlaceAndAddWord`, `RegisterIdler`) -
  `docs/views/README.md`, "What nothing calls".
- ROM bugs (fixed): `HitsOldHilitedInk` compares the ink lookup with 0
  rather than nil and drops `PtInRect`'s answer, so it says yes for any
  selected polygon view wherever the point is; `ShutDownUnicode` leaves
  the converters installed over the maps it frees, with `gUnicodeInited`
  still set.  The US ROM's `gUnicode` (0x0c107790) is two tables of five
  {map, converter} pairs and a count at +0x50 (`docs/frames/README.md`
  corrected; the host keeps its one-table struct).

## 2026-10-15: The T-Deck Pro port, done

The owner judged the T-Deck Pro port done (pretty much), so its three
sections were moved here from `docs/next-steps.md` as they stood; what
each still names as "Next" or "Not yet" stays in its own page
(`docs/host-tdeck-pro.md`, `docs/host-tdeck-pro-phone.md`,
`docs/host-tdeck-pro-mesh.md`), to be taken up only if asked for.

### MeshCore on the T-Deck Pro (branch `tdeck-meshcore`, 2026-10-13)

`docs/host-tdeck-pro-mesh.md`.  Done: MeshCore and RadioLib vendored
(`src/thirdparty/meshcore`); the mesh engine (`hal/host/HostMesh.h`,
ported from lilyphone1) with a desktop's pretend air (`newton --mesh-air`,
`meshpeer`, ctest `hal.MeshPeers`); the natives and the Mesh application
(`comms/host/HostMesh.ns`, ctests `host.NewtonMesh.<size>`); the board's
SX1262 (`tdeck_lora.cpp`); the radio's settings as values, MeshCore's
community presets filling them in (`tools/mesh/meshpresets.py`), in the
Mesh application's Prefs (its "i" button) with the radio's power.  On the board: up,
announcing, switched off and on; hearing since its antenna switch is
turned to receive; contacts as Names cards, channels, location in adverts
(`docs/work-log.md`, 2026-10-14).  Next: a message exchanged with a real
node on the board (the owner's other MeshCore devices); then the WiFi
companion (MeshCore's companion protocol on TCP 5000) if wanted; the rest
is the doc's "Not yet".

### A small device: the T-Deck Pro (branch `tdeck-pro-investigation`, 2026-10-10)

`docs/host-tdeck-pro.md`.  Done: the investigation; 32-bit builds
(`src/cmake/zig-x86-linux.cmake`, `zig-arm-linux.cmake`); a device spike
on the owner's board (`tools/tdeck/spike`: the panel, touch, keyboard,
memory speed); the tree compiled for the ESP32-S3 (674 of 678 files);
a device-sized run (2 MB kernel heap, 512 KB NewtonScript heap, 32 KB
stacks: both walkthroughs pass); the baked object image (`newton
--bake-objects`, mapped read-only); **NewtonScript on the board**
(`src/host/esp32`, milestone A: the baked objects mapped from flash, the
REP on USB; 100-500x the desktop's time, the allocating code worst);
**the OS booted on the board** (milestone B: the kernel's tasks on
FreeRTOS, the newt world at 240x320, a NewtonScript prompt evaluated in
it; up in 62 s); **the panel, touch screen and keyboard** (the
Newton on the e-paper, partial refreshes over what changed; set-up found
with a webcam on the board, `tools/tdeck/camshot.py`/`panelprobe.py`).
**The store on the board's flash** (the `store` partition, kept between
starts); **a 3 s start** (from a minute: C++ exception tables sorted, two
quadratic lookups made hashed - tools/tdeck/profile.py); **a 32-bit build
in the tests** (`tools/host/wsl32.sh`: the x86 build under WSL, all 425
pass).  **WiFi**,
set up in Internet Setup's Host network setup (scan, remember, join any
remembered network in range; not yet tried on a real network); the panel
following the Newton turned to landscape; the clock set from the network
(SNTP) once joined, or by hand (`!time`); **the store's writes batched** (a driver's run of words in one flash write: soup adds and removes ~1.7x faster); the battery read from its gauge; a network printer found and a test page printed (`docs/work-log.md`, 2026-10-14).  Next: NewtonScript's speed (the
object heap in PSRAM); the built-in packages' frames baked; the applications at 240x320 (some ask to rotate); later the
panel's own waveforms for speed and grays (docs/host-tdeck-pro.md, "Order
of work").

### The T-Deck Pro as a phone (branch `tdeck-cellular`, 2026-10-12)

`docs/host-tdeck-pro-phone.md`.  Done, step 1: the 4G module (an A7682E)
driven by a portable AT engine (`hal/host/HostCellular.h`, ported from the
owner's lilyphone1) with NewtonScript natives, a fake module for the
desktop (`tools/modem/fakecell.py`, ctest `host.NewtonCellular`), and the
board's driver (`tdeck_modem.cpp`): on the owner's board it registers,
reads the network's time and answers `HostCellCommand` (it needs the
battery fitted - its supply runs from it).  Step 2: the module a
telephone provider for the ROM's own Phone transport (the 'cell comm
tool, `comms/host/HostCellTool.h`; ctest `host.NewtonPhoneCall`): the
Names card's Call and the Calls log make and take calls; on the board the
transport listens from the start.  Not yet tried: a real call each way.
Step 3: text messages, a transport of the In/Out Box
(`comms/host/HostText.ns`, ctest `host.NewtonTextMessage`): sent from
anything with a text format.  A Messages application
(`comms/host/HostMessages.ns`, ctests `host.NewtonMessages.*` at four
screen sizes): conversations, replies, new messages; received texts go to
it, not the In Box.  Not yet: the Action picker on a message, scroll
arrows, an alert with Reply/Show, messages longer than one SMS.  The store's flash writes are batched (2026-10-13, docs/host-tdeck-pro.md
"Batched store writes").  Step 4,
fax - the module has no fax
class (`+FCLASS: 8`), so an internet fax service or nothing.  Not yet
tried on the board: a real text each way.

## 2026-10-15: The protocol glue

The owner asked for the "protocol glue" category of
`uncited-categories.tsv` (368 functions, 9 KB) to be done; it is empty:
coverage 19283 citations, 13307 of 16671 functions (79.8%), 88.7% of the
code; 490 ctests.

- **Interface stubs, `Sizeof`, `ClassInfo` (152 + 2)**: every one the
  three-instruction dispatch through the implementation's table (the
  bodies that looked real - `IsPending`, `WakeUp`, `BufferCompleted`,
  `Translate`, ... - are the same stub with class-info data after it),
  cited at the interface's declaration with its slot checked against the
  declaration order (`docs/protocols/README.md`, "Citing the glue");
  `Sizeof` at the implementation's `PROTOCOL_IMPL_SOURCE_MACRO`.
  `SoundCodec.h`'s address-only notes had pointed at data and were never
  checked; they now name the stubs.
- **`TQDLibraryDriver`** (`qd/QDLibrary.h`): QuickDraw as a protocol, 196
  methods - and every one calls itself: each member's unqualified call to
  the QuickDraw function of its name finds the member (`CopyBits` keeps
  `this` in r0 and `bl`s itself; the short ones are `b .`), so all but
  `New`/`Delete` spin or run out of stack.  Nothing in the ROM registers
  it.  ROM BUG (fixed): the host's passes each call on (`NEWTON_ROM_BUGS=1`
  calls itself); ctest `qd.QDLibrary`.  `classinfo.py` reads dispatch
  tables past 128 slots now (this one has 200).
- **`TPinPad`** (`alert/PinPad.h`): the ROM's TDrawInterface - a box drawn
  straight on the screen, the alert font's strikes, the pen polled
  directly; registered by `RegisterPinPad()` after the alert manager
  (DEVIATION: the ROM's `InitGraf` does it).  ROM BUG (fixed): `Delete`
  leaves the style's ref handle.  ctest `alert.PinPad`.
- **`TStoreDriver`** (`stores/flash/FlashStoreParts.cpp`): a RAM store's
  memory, the persistent part read down the byte lanes (offset o is lane
  `3^(o>>17)` of word `o&0x1ffff`), with a resumable `PersistentCopy`;
  `TFlashStore::Init` still refuses RAM stores, so nothing reaches it yet
  (`stores.FlashStore`'s `TestStoreDriver`).
- `host.NewtonMonthOverview` failed from 18:00 in Australia on the 15th:
  the Newton's today is its home city's (Cupertino's), Dates selects today
  and the month view inverts the selected day's box, so the meetings'
  bars on the 15th came out white.  The demo uses the 16th when today is
  the 15th.

## 2026-10-15: The public API the ROM does not call, and the dead code

The owner asked for every public API function, even those the ROM never
calls, and the code dead in the U.S. ROM.  Both categories of
`uncited-categories.tsv` are empty: coverage 18914 citations, 12938 of
16671 functions (77.6%), 88.4% of the code; 488 ctests.

- **Public API (44)** (`docs/armcpu/README.md`, "The public API the ROM
  does not call"): `TCRC16::ComputeCRC(CBufferList&)`; `TIdleTimer`
  (`utility/IdleTimer.h`, every function a bare return in this ROM) and
  the third `TAEventHandler::ResetIdle` (a `sync_ddk_headers.py` patch
  declares it); `TUCTTable` (`os600/kernel/UCTTable.h`: 32 task queues,
  nothing in the ROM makes one); `TGCSafeList`/`TGCSafeSortedList`
  (`frames/GCSafeList.h`); `ROMSoupBounds`; the five-argument
  `SetVariableOrGlobal` (always flags 7, as the ROM's `mov r3,#7` - the
  armcpu glue passed the caller's r3 before); `TView::DoCommand`/
  `RealDoCommand`; `TEndpointEventHandler`'s `CallService` family;
  `HasDigits`; `GetNewtTaskPort`/`GetNewtRootView`;
  `GetCardReinsertionInfo` (`gCardReinsertionTracker` now the ROM's
  0x10-byte struct); and the out-of-line inlines (`RCHAR`,
  `RefToUniChar`, `FrameHasSlot`, `IsSubclass`, placement new).  armcpu
  answers every entry (`PrivateJumpTable.cpp` regenerated).  New ctests
  `utility.PublicAPI`, `os600.kernel.UCTTable`, `stores.CardReinsertion`.
- **Dead in the U.S. ROM (56)**: `MemBufferPipe` (`utility/Pipes.h`); the
  package validation driver (`packages/ValidatePackage.h`, and the real
  `TPackageEventHandler::ValidatePackage`, reached when a
  "TValidatePackage" implementation is registered); TextArrow (`StdText`'s
  operation 0x2000); `IsFirstByteOf2Byte` in the compiler's file reader;
  the ink codec's default point procs (`DecoderOpen`/`EncoderOpen` in the
  ROM's shape); the sixteen-bit Airus walkers (kind-5 dictionaries); the
  French/German accent checks (`CheckDiacriticsDirections`, tables by
  `regenerate.py diacritics`, reached when a locale names an
  `enabledLanguage`); the math views (`views/MathViews.h`, classes 84-86
  made by `BuildView` as the ROM's switch does).
- ROM bugs found (fixed behind `RomBugFixed()`): AE16_Verify/NextSet9 read
  the sibling offset a byte short; AE16_NextSet9 reads the next node's
  flags at +1 and assembles attributes low byte first; AL16_NextSet9
  follows a leaf's first-child offset; AnalyseDiacriticsDirection leaves
  two class lists unterminated.  Host mis-ports corrected: `CopyBufferHack`
  did not copy a sixteen-bit word; `AE8_NextSet9` cleared the attribute
  per node where the ROM keeps one for the row (a ROM QUIRK).
- Found, not fixed: `packages.PackageManager` passes without running most
  of its scenarios - `ROMAt(kSetup)` reads the romsrc objects' copy of
  the extension, `TestPackagePipe` throws, the world warm-reboots and main
  still prints "all passed" (`TestValidator` runs first, on a synthetic
  package, so as not to depend on it).

## 2026-10-15: A Developer page in Prefs, and no AppleTalk

The owner asked for Newton Devices' AppleTalk panel to go from the Prefs
list (the host has no AppleTalk) and for a Developer page for tools like
the NewtonScript profiler.  The AppleTalk `RegPrefs` is taken out of
Newton Devices' install script (DEVIATION, `romsrc/rex/newtdev/README.md`);
`src/host/HostDeveloper.ns` is a Prefs page beside the Host one, on every
host: "Profile NewtonScript" on and off, "Write profile" (to
`<store>.nsprofile.txt`, a notice saying where; the console on the
T-Deck Pro) and "Clear" (`docs/host-settings.md`, "The Developer panel";
ctest `host.NewtonDeveloperPanel`).

## 2026-10-15: The public API's runtime and fixed-argument forms

The uncited "runtime and overloads" category (65 functions) turned out to
be mostly a gap for packages' native code: 64 of the 82 public jump table
entries in it had no armcpu glue, and an unanswered entry stops the CPU
(armcpu never runs the ROM's own copy).  Reconstructed: `NSSend`,
`NSSendProto`, `NSSendIfDefined` and `NSSendProtoIfDefined` of every
arity up to six arguments and their `WithArgArray` forms,
`NSCallGlobalFn` of four to six and `NSSendRootMessage` of two to six and
its array form (frames/Interpreter.cpp, views/RootView.cpp).  armcpu now
answers all 64: the sends and calls (from registers and the stack into
the `WithArgArray` forms), the RefArg tests and makers (`IsInt`, `IsPtr` -
the low bit, so a magic pointer too, as the ROM's - `MAKECHAR`,
`MAKEIMMED`, ...), `RefStruct`'s and `TObjectPtr`'s constructors,
`realloc`, `SetMemory`, `MinMax`, errno's address, and `__vec_new`/
`__vec_delete`, which call the package's own constructors and destructors
back through `ARMCall`.  The category keeps the compiler's own runtime
(11 functions); 18807 citations, 77.0%.  Tests: `armcpu.PackageNativeCPU`
calls each through its public jump table address; `frames.Interpreter`
the new arities.

## 2026-10-15: The recogniser's replay metrics

The ROM carries Apple's recognition accuracy harness: the arbiter's replay
mode, `HandleReplayUnit` in place of the unit handler, and
`WriteTapStats`/`PrintMetrics` tallying, for each replayed word, whether
the recogniser's units cover its strokes, where the right reading stood,
the scores and times; control strings (`**0`...`**7`) turn learning on,
simulate a writer who corrects, scale the ink, and so on (27 functions,
`recognition/ReplayMetrics.h`).  Nothing in the ROM drives it - the
replayed units came from Apple's test tools' "TAP files" - so the host
gives it a 'WRPL' recogniser of its own (`recognition/WordReplay.h`,
DEVIATION) fed by a word journal (the stroke file plus labels;
`JournalReplayWords`), and `tools/recognition/replaymetrics.py compare`
runs the same writing through Rosetta, ParaGraph and the host's engines
(ctests `host.NewtonReplayMetrics`, `.romBugs`, `tools.ReplayMetrics`).
Found on the way: `VUnitInClass` had the word types' literals
byte-swapped ('WRXR' for 'XRWR', 'JANK' for 'KANJ'), so a cursive
area's recognition counted no words and ParaGraph's "mum" and "nun" lost
to the scrub (`host.NewtonCursiveJoined` now reads "on no Mom to nun");
a ROM BUG (fixed) in `HandleControlString` makes every smaller ink scale
nought; the arbiter's +0x21 was misnamed `fWaiting` (it is `fReplaying`).

## 2026-10-15: A NewtonScript profiler

The ROM calls a frames function profiler on every call, send, return,
exception unwind and collection, but has none of its own
(`EnableFramesFunctionProfiling` 0x002d41f4, `InstallFramesFunctionProfiler`
0x002d424c; "on" is the word 'ffpe').  The hooks are reconstructed - with
the fast loop off while a profiler is in, as the ROM's - and the host has
a profiler behind them (`frames/FunctionProfiler.h`): calls, inclusive and
exclusive time per function and the collector's time, named when the
report is written (`functions.X`, `vars.x`, an implementor's slot, the
romsrc path by `tools/host/nsprofile.py`).  `NEWTON_NS_PROFILE=<file>`
profiles a whole run; `HostNSProfileStart`/`Stop`/`Report` do it from a
script or the T-Deck's console.  A ROM BUG only a profiler could hit -
an unhandled exception popped one state too many with a profiler
installed - is fixed beside the ROM's code.  Ctests `frames.Profiler`,
`host.NewtonScriptProfile`, `...File`, `...Report`.

## 2026-10-15: same() paths survive edits to functions

A `same("...")` definition and the layout's alias lines name an object by
the path a compiled function holds it at (`...literals[3]`), and an edit
that moved a function's literals broke the build (Internet Setup's edit
slip, changed for the T-Deck Pro, had to have its same() and alias
mended by hand).  The builder now takes a same() object from wherever a
compiled function still holds it - the same() path or any alias line's,
the reading most of them agree on - drops one no function holds any more
(unless something else names it), and finds a moved literal's alias by
its contents among that function's own literals' aliases.  That last
also put back a sharing the NIE's edit had lost: InetStartUp's nested
function at a moved index was laid out a second time (the NIE package
60 bytes smaller now).  ctest `tools.ROMSourceFunctionEdit`: Internet
Setup with the paths from before its edit builds to the same bytes, and
with the edit slip no longer using the shared function it builds with
one copy of it.

## 2026-10-15: No `.origin` to go stale

A protocol part's ARM source carried an `.origin` line - its offset in
the package - which the packer works out anyway; when a part before it
grew (the NIE's change to its source made part 8 twenty bytes longer)
the committed line was left behind.  A part of a package `newtonpkg.py`
unpacks, and a native binary of `romsrc/`, now has none (a comment says
where its origin comes from); the packer and the builder give it.  A
standalone `.s` from `newtonarm.py unpack` keeps its `.origin`.  The
object file is the same.

## 2026-10-15: Native code held once

Newton Devices' `devInstallScript` held the driver's native module seven
times over, as hex (`call kBinaryFromHex with (...)`) in the frame
literal it installs, beside the module's ARM source (`native(...)`): an
edit to the `.s` would have left the function's copies as they were and
the function laid out a module of its own.  The decompiler now names
native code a function holds (`'|romsrc:object:<ref>|`) and the builder
puts the definition at that ref in its place, as it does the native
function stubs (`docs/frames/decompiler.md`).  The object file is the
same.

## 2026-10-15: The NIE's last functions as source

The six functions of the Newton Internet Enabler's packages that were
still bytecode, and Cardfile's `obj_73d459` (the one function of the
ROM's own packages that was), are source now: no function in `romsrc/`
is bytecode.  The decompiler and builder learnt the NTK compiler's ways
(`docs/frames/decompiler.md`, "The NTK's own compiler"): its native
functions, which no source makes, pushed or closed over (stubs the
builder replaces with the native function's definition), argFrames with
0 where the host's compiler leaves nil, an unused `'stringer` literal,
frame literals of more than 20 slots (whose maps the host's compiler
sorts), and nested functions it shared.  Found on the way: once
`UnitsInstalledScript` was source, its own copies of InetStartUp and
InetShutDown needed the NIE's change too, or the function table they
install is a copy with Apple's code (16 NIE tests failed until they had
it).  All 476 ctests pass.

## 2026-10-15: Every binary of romsrc/ as text

The owner asked for the binary files left in `romsrc/` to be decoded into
forms that can be edited.  Every one has a text form now, built back byte
for byte (`docs/rom-free/README.md`, "Every binary as text", has the
table): the locales' Airus dictionaries as `.lex` graphs; the ink code
books, trigrams, Letter Shapes strokes and the cursive recogniser's
trained tables as `texttable`s (`tools/tables/inktables.py`,
`hwrtables.py`); the 32 QuickDraw pictures as opcode text and PNGs
(`tools/pict/`); WorldData's store as its entries, indexes and word hints
rebuilt by replaying the ROM's soup code (`tools/stores/newtonstore.py`);
the protocol parts and NTK native modules as ARM source with our own
ARMv4 assembler and disassembler (`tools/armpart/`); and the NIE's three
packages as directories whose frames parts are NewtonScript trees.  The
object file the tree builds stayed the same through each step but for
the builder's stamp, until two deliberate changes: ScreenBuffer's and
ScreenDrivers' branches into the patch table now follow `--relayout`
(22 had been 0x1a00 off), and the NIE's byte patches became source
edits.  All 476 ctests pass.

Found on the way: `Rtrig` (the 'Trigrams table) is read by nothing in the
ROM, and @145 is `Rparagraphcodebook2`, the ink code book
(`tools/tables/README.md`); a compiled frame spells a symbol as the
compiler first met it, so `same()` paths now match slots whatever their
case; NTK's bytecode fallbacks have a three-slot argFrame where the
host's compiler makes none (the ` argframe=` record flag).

## 2026-10-14: The ROM extension's other pieces and the parameter block as text

`romsrc/rex/` kept everything around the packages' frames parts as raw
binaries, and `romsrc/romdata/gParamBlock.bin` the parameter block. They
are text now, built by `tools/rex/rextext.py` (`tools/rex/README.md`),
every one byte for byte. The header's config entries name the `rex.tsv`
pieces they cover, and its length and offsets are worked out. The `dio`,
`gpio` and `ralc` tables are rows under column names taken from
`TBIOInterface::Init` and `TGPIOInterface::Init`. The page tables are
runs of descriptors, `fexp` refs with their objects' paths, and `jump`
the branches' targets: it is seen at 0x01e00000 (`UseROMJumpTables`,
`BuildPatchTablePageTable`), and all eighteen go into ScreenBuffer's
and ScreenDrivers' code. The padding is a fill byte and an alignment.
The package directories have their strings as strings and their sizes
worked out from the parts. `gParamBlock` is a word to a line, named by
the ROM's symbols; its unnamed words at 0x1400 and 0x1800 are the two
coarse page tables of the starting MMU map.

`romsrc.py` builds the text pieces in both its paths. With `--relayout`
the header and the directories are made from where the pieces now lie,
rather than patched. It still reads `.bin` pieces (the tag
`romsrc-rom`), and `extract` writes the text forms. Verified:

- the committed tree's object file is unchanged but for the builder's
  stamp, and so is `edit-test`'s;
- `--git-ref romsrc-rom --original --check` and `roundtrip` are still
  the ROM's, and a fresh extraction writes the committed text exactly.

ctests `tools.RExText`, `tools.RExTextROM`.

## 2026-10-14: Mesh on the board - hearing, contacts, channels, location

The Mesh application on the T-Deck Pro, after its first day
(`docs/host-tdeck-pro-mesh.md`):

- **The board was all but deaf**: the owner's other MeshCore receiver had
  a morning of channel messages and the board none.  DIO2 drives the
  SX1262 module's antenna switch, and nothing turned it to receive
  (lilyphone1 has the same omission); with `SX126X_DIO2_AS_RF_SWITCH`,
  the 2.4 V TCXO and the boosted receive gain (LilyGO's own example and
  Meshtastic's variant) it hears.  `HostMeshStatus()` says what the radio
  hears (packets read before MeshCore parses them, the frequency error,
  channel packets of channels known and unknown), a per-packet trace and
  `tools/mesh/meshdecode.py` take a missed message apart, and a radio
  found out of receive (a missed interrupt) is put back.  The poor
  reception left after that was a screw missing: the antenna's spring
  contacts.
- **Contacts are Names cards** (the owner's choice), added by key; a full
  contact table makes room.
- **Channels**: hashtag channels by name, private ones by their secret,
  up to 8, kept across restarts (the message the board had missed was on
  a channel it was not in).
- **Location**: the node's position in its adverts and Send Location,
  from the host's GPS (the board's own u-blox M10; the Host panel's "The
  GPS on" switches it off to save the battery).
- Deleting messages, a Reply line that grows, Prefs from the "i" button's
  menu, and one alert slip of the application's own while it is closed
  (as Messages').

## 2026-10-14: Network printers on the reMarkable and the T-Deck Pro

The owner could not print from either device: the reMarkable no longer
found their printer, and the T-Deck's Print slip offered no network
printer. Two causes. The host's DNS-SD layer
(`print/host/dnssd/HostDNSSD.cpp`) browses with `DnsServiceBrowse` on
Windows and `avahi-browse` on Linux, and with nothing at all elsewhere: the
tablet found no printer, and ESP-IDF had no browse. And the T-Deck never
installed the network printers - `HostInstallIPPPrinters` was not called
from `DevicePreMain` and the Network Printers panel's source was not
embedded, so `HostLookForPrinters` was an undefined function on the board.

Where the host's browse is missing or finds nothing, an mDNS question of
our own is now put on the link through the host's sockets
(`HostDNSSDQueryMDNS`): a legacy unicast query for `_ipp._tcp.local` from
an ephemeral port, sent on every IPv4 interface, with a second round for
the SRV, TXT and A records the answers leave out. Sending on the default
route alone found nothing on the development machine - Windows routes
multicast to a virtual adapter - though the printer answered as soon as
the query went out of the Wi-Fi interface. On the development machine the
question finds the owner's HP Color LaserJet with the same URI as Windows'
own browse. Its buffers are static: the browse runs on a `std::thread`,
which ESP-IDF gives 3 KB of stack. The T-Deck now installs the IPP
printers (no PNG host printer: the board has nowhere to put pages); it has
no TLS, so no `ipps://`. ctest `print.HostDNSSD` takes canned answers
(compressed names, a dot in an instance name, an answer without an
address, a cut-off packet); `NEWTON_TEST_MDNS=1` asks the real link too. On the T-Deck the HP was found and a test page printed on it (`docs/host-tdeck-pro.md` "Printing"); on the reMarkable (which has no `avahi-browse`) the HP was found and a test page printed too. The panel's alerts used `kNotifyAlert`, which is no constant in source compiled at run time: tapping Add with no printer picked - all the tablet's empty list allowed - threw -48807 (now 3).

## 2026-10-14: The host's battery on every host

The host's battery driver (`power/host/HostBatteryDriver.cpp`) read only
Linux's `BAT0`/`BAT1` and the mains as `AC`, `AC0` or `ADP1` - which
missed WSL's `AC1` - and nothing on Windows or a board. The reading is now
its own seam, `power/host/HostBattery.h` (plain C++, so board code can use
it): a pinned reading (`HostSetBattery`, for tests), else a board's gauge
(`HostBatterySetSource`), else the operating system - Windows'
`GetSystemPowerStatus`, macOS's IOKit power sources (written, not yet
built on a Mac), Linux's `/sys/class/power_supply` with the supplies found
by type (the reMarkable's battery is not `BAT0`). The T-Deck Pro's
`tdeck_battery.cpp` reads its BQ27220 gauge and BQ25896 charger. The
driver now reports the voltage, currents, temperature and charge state
the host gives, and `batteryLow` at 10% so the ROM's `MainBatteryCheck`
warns; a host with no battery is still a machine on fresh cells.

Found on the way: on a laptop on the mains the ROM's idle script never
puts the machine to sleep, so `host.NewtonPower` now pins its battery
off the mains (it prints the host's own first); and the BQ27220 stretches
the I2C clock while it wakes, beyond the ESP32-S3's default bus timeout,
so the board's bus timeout went to 13 ms (`docs/host-tdeck-pro.md` "The
battery"). On the reMarkable the docked Marker's battery is a Wireless
supply online, which was being taken for the mains: a supply with a
capacity of its own no longer counts (`docs/host-remarkable.md` "The
battery"; read there: 98%, 8.77 V, charging).

## 2026-10-14: armcpu.ARMProtocols failing now and then

`armcpu.ARMProtocols` failed about one run in five under `--repeat
until-fail:20` (and once in a full `ctest -j8`) at
`GetCardSlotStores(0, stores) == 1`.  Not a race with the PSS manager or
card server tasks, as it looked: the test makes its own `TPSSManager`
with `new` and never runs the world, and the slots are cleared only by
`MainConstructor` (`SPSSSlotInfo::Clear`, as in the ROM; the constructor
leaves them alone), so slot 0's other store infos held whatever the heap
had there and a stale non-nil `fStore` was counted as a second store.
The test now clears the slots as `MainConstructor` does; 50 runs of 50
pass.

## 2026-10-14: A GPS receiver on the serial port

Three GPS applications added as fixtures (GPS Map 2.1 with its SatNav
card driver and simulator, GPS Monitor 2.0b9, GPS View 3) and read with
`pkgns.py`: each opens an asynchronous serial endpoint and reads NMEA
0183 off it, GPS View expecting a DeLorme Tripmate's ASTRAL handshake.
The owner chose the serial interface only, so the host's GPS is a
receiver at the far end of the external serial port
(`hal/host/HostGPS.h`, `HostSerialChipSetGPS`; `docs/comms/gps.md`):
pretend (a circle, or standing still and moved by script), a log
replayed, TCP, gpsd or a receiver on a host serial port, as an NMEA
receiver or a Tripmate - `newton --gps`, `--gps-kind`, and the Host
panel's "GPS on the serial port".  All three applications follow it
unchanged, GPS Map's 38 KB of native code on armcpu (ctests
`host.NewtonAppGPSMonitor`, `.GPSView`, `.GPSMap`; `hal.GPS`,
`hal.GPSReplay`).  On the way: the serial discard option (`'sdsc'`) was
missing from `HostOptionLayouts` (GPS Map sends it); GPS Monitor blanks
its track at any speed with its default GGA+VTG sentences, the
application's own bug (a VTG's speed test the wrong way round).
Then, so the main port stays free for docking, the receiver went onto a
serial port of its own: a second host chip at `'mdem'`, the port the ROM's
ModemLocations call "Internal Modem" and GPS Map "Serial Port 2", where
GPS Monitor and GPS Map are pointed in their own Prefs (the demos do it
with the pen); GPS View never names a port and keeps the external one
(the Host panel's "GPS receiver on", `--gps-port 1`).

## 2026-10-13: MeshCore on the T-Deck Pro (branch tdeck-meshcore)

The owner's lilyphone1 MeshCore node brought over
(`docs/host-tdeck-pro-mesh.md`): MeshCore, Crypto, ed25519, base64 and
RadioLib's SX126x driver vendored with their licences; a portable engine
(`hal/host/HostMesh.h`) on its own thread; a desktop's pretend LoRa air
over UDP multicast and `meshpeer`, so the application is tested with no
radio; the Mesh application, Messages' design; the board's radio through
a RadioLib HAL of its own on ESP-IDF; the Host settings for the radio's
power and preset.  On the way: lilyphone1's mesh clock was never ticked,
its contacts were not kept, and it cut the power to a radio still
listening (all fixed here); PlatformIO names objects by file name, so
ed25519's `sha512.c` and Crypto's `SHA512.cpp` collided on a
case-insensitive file system (each mesh source compiled through a
forwarding file); RadioLib's `Module::init` starts a HAL by `init`, not
`spiBegin`; `std::random_device` wants `getentropy`, which ESP-IDF's C
library has not; a contact list saved at every advert would have worn
the board's 24 KB NVS out, so it is saved only when it changes.

## 2026-10-13: the T-Deck's panel cleaned up only where it changed

The panel's clean-up (a full, flashing refresh) ran 30 s after any partial
refresh, so a still screen whose clock changed each minute flashed every
minute - the battery (the owner's ask).  Partial refreshes since the last
full one are now kept as a map of the bytes they redrew: the whole screen
is cleaned up only once they cover `cleanArea` of it (5 %), and less is
cleaned up after `localClean` (10) of them over just its rectangle, by two
partial refreshes to it inverted and back.  A full refresh over a window
was tried first and photographed: it greys the white outside the window
(docs/host-tdeck-pro.md).  Both on the Host prefs page.

## 2026-10-13: the T-Deck's store writes batched

The store's driver's run of words (its `BeginWrite` to its
`ReportWriteResult`) gathered by hal/host/HostFlash.cpp and given to a
backing in one write, and the board's writer programming a whole run
through its internal-RAM sector buffer - one hand-over a run, not one a
word: ten Names cards added in ~250 ms rather than ~420, removed in ~190
rather than ~315 (`tools/tdeck/storebench.py`; docs/host-tdeck-pro.md,
"Batched store writes").  On the way: the work machine crashed mid-link
and left 22 test executables zero-filled that ninja thought up to date
(found by "Not Run" in ctest; deleted and relinked); and the benchmark's
first remove loop had no `begin`..`end` around its `while` body, so its
`c:Next()` never ran and it spun on the first card - looking like a hung
store, with each run's cards piling up behind it.

## 2026-10-12: Messages, the application

Texts as conversations rather than In Box items (`docs/host-tdeck-pro-phone.md`,
"Messages: the application"): `comms/host/HostMessages.ns`, built in with
the cellular provider, installed as a form part installs an application
and given an Extras icon, receiving through the In Box's `AutoPutAway` and
sending with `Send` (hidden, a completion script), laid out from
`GetAppParams` for any screen - side by side at 400 wide - and tested at
240x320, 320x480, 480x320 and 810x1080 (ctests `host.NewtonMessages.*`).
Mockups first (https://claude.ai/artifact/LYYrm5ksveSNVE2HSAK2Lq).  The
ROM's 1.x proto name table (`@269`) named most protos; the picker's label
on the host, the packed bold font, `StrTokenize`, `StrTruncate` and the
reserved words `in` and `to` cost some time.

## 2026-10-12: text messages through the In/Out Box

Step 3 of the phone (`docs/host-tdeck-pro-phone.md`): a transport, "Text
Message" (`comms/host/HostText.ns`), made from the ROM's protos as the
Newton Programmer's Guide says a transport is made - sending anything with
a text format to the Names file's numbers, receiving each SMS into the In
Box as a Note titled with the sender's card (ctest
`host.NewtonTextMessage`, fakecell.py's new `--refuse`).  On the way: the
protos found by their slots (protoFullRouteSlip @655, protoAddressPicker
@259); a slip's own views are `stepChildren` (as `viewChildren` they
replaced the proto's Send button); `TextScript`'s "reserved" argument is
the data; Notes' `AutoPutaway` filed every received text in the Notepad
at once unless the transport says `dontAutoPutAway: 'never`; `foreach`
does not walk a string's characters; a slot `sendRequest` is the method
`SendRequest` (symbols are case-insensitive); `to` is reserved; a
message's time is GMT, so the native gives its age too.  The engine gives
received messages to each reader, as it does call events.

## 2026-10-12: calls through the ROM's own Phone transport

Step 2 of the phone (`docs/host-tdeck-pro-phone.md`): the host's cellular
module registered as a telephone provider (`comms/host/HostCell.ns`) over
a comm tool of its own, the 'cell service (`comms/host/HostCellTool.h`),
which answers the `'tapiEndpoint`'s options and turns the engine's call
events into T_TAPIEVT events - so the ROM's Phone transport and Calls log
make, take and log calls unchanged (ctest `host.NewtonPhoneCall`).  On the
way: a ROM bug, `ItemCompleted` deciding whether to hang up from a status
it has just overwritten (fixed behind `RomBugFixed()`; unseen on a
MessagePad, whose only provider holds no call); a reconstruction slip,
`TSerialEndpoint::HandleEventReply` dropping a tool event's code and data
on the way to the script endpoint; the ROM registers a provider of its own
at boot ("Speaker", no service), so "none chosen" means a provider without
a service; the engine moved to `hal/host` (`hal_host_cellular`), gave each
event reader its own queue (the tool and a script's natives each took the
other's events), learnt keypad tones and the speaker, and
`HostCellularWillRun` (the board's task starts the module for half a
minute before the engine runs, and the Newton's side, booting meanwhile,
must count it as there).  On the board the transport listens on the
Cellular provider from the start.

## 2026-10-12: the T-Deck Pro's 4G module driven

The first step of making the board a phone (`docs/host-tdeck-pro-phone.md`).
The ROM, read first, turns out to have a whole telephony framework - the
Phone transport `|PhoneHome:Newton|` with incoming calls, caller ID and
Take Call, the Calls log, and the `'tapiEndpoint` (@662) over providers
registered with `RegCommConfig` - but registers no provider of its own;
that is step 2.  Step 1: `hal/host/HostCellular.h`, a portable engine owning
the module's byte link, ported from the owner's lilyphone1 (its URC
handling, UCS2 texts, CLCC polling, the network's time); the natives
`HostCell*`; `tools/modem/fakecell.py`, an A76xx for `newton --cell-port`
(ctest `host.NewtonCellular`; `hal.Cellular` tests the parsing); and the
board's driver, `src/host/esp32/main/tdeck_modem.cpp` (UART1, the supply
GPIO 41 released from GPIO hold, the power key GPIO 40).  On the board:
the module answered once the battery was fitted (its supply, an SGM6609
boost, runs from the battery - the owner found it from the circuit),
registered on its home network, set the board's clock from the network's
time, and reported `+FCLASS: 8` - voice only, no fax.  On the way: the
engine is its own library (`hal_host_cellular`), since `<thread>` and
`<mutex>` reach `<locale.h>`, which `src/intl/Locale.h` shadows; a status
slot named `call` cannot be read in NewtonScript (`call` is a reserved
word: `callState`); fakecell.py stopped at the first emoji it printed on
a Windows console (stdout now UTF-8).

## 2026-10-12: Time Zones' closest-city slip on the T-Deck Pro

The slip `ValidateConfig` puts up for a worksite with no city (Time Zones'
"This worksite is incomplete.  Please choose the closest city") is 284
wide, and on the board's 240-wide screen was cut off at both sides; it is
now the screen's width where it will not fit, and its keyboard the slip's
(`romsrc/functions/obj_646cf1.*`, DEVIATION) - the city list it opens fits
already.  On the way, a builder bug: the slip's `viewSetupFormScript` had
been `func() nil`, whose bytecode the ROM shares, and the layout's `alias`
for its `instructions` made the build use the shared binary whatever the
function now compiled to - the edit was dropped without a word.
`romsrc.py` now keeps an alias only while the compiled object is the same
as the one it names (names of slots matched whatever their case, a
compiled frame map taken as the ROM's map); `--git-ref romsrc-rom --check`
is still identical to the ROM.

## 2026-10-12: Internet Setup on the T-Deck Pro's small screen

The ROM asked to turn the screen whenever an application wanted more than
320 high, and turned it upright - which the board already was - so
Internet Setup asked at every open; not asked now when upright already
(`romsrc/functions/obj_642059.Open.ns`, DEVIATION).  Internet Setup's edit
slip was 320 wide: the ROM's floater took away its 304-wide bounds, which
did not fit 240, and left the template's 320; one word of the package
(`romsrc/rex/inetstup.patches.tsv`) gives it the walk-through layout's
bounds, which fit (and are 304 wide on a MessagePad, as before), and three
make its keyboard the slip's width.  The Typewriter keyboard is the
screen's width where its small size will not fit.  The board answers the
keyboard gestalt as an eMate does, so the system takes its keyboard as
connected and leaves the on-screen keyboards out until asked for.  The
Wi-Fi editor has a fixed height (its list top-justified, as protoTextList
sets its own height).  `pkgns.py --where/--slots` find a package's frames
and the file offsets a patch names; `panelshot.py` copes with a WiFi log
line spliced into a picture.

## 2026-10-12: The T-Deck Pro joins a real network

Internet Setup would not open on the board: its PreMain never started the
host's link for the NIE (HostLinkStart), so there was no module.  Now it
does, HostLink.ns compiled in at configure time.  The Wi-Fi slip keeps to
the visible part of Internet Setup's 320-wide slip; the event task's stack
is 4 KB (2304 bytes overflowed when an address came, a restart at every
join); the console's `!tap x y` answers a modal dialog.  The owner's
network joined, and the clock set from it.

## 2026-10-12: The T-Deck Pro's clock set from the network

Once WiFi is joined, SNTP (`pool.ntp.org`) sets the board's clock
(`tdeck_wifi.cpp`), and the Newton's is set from it each time
(`newtonmain.cpp`, `TURealTimeAlarm::SetTime` in GMT).  The console's
`!time <seconds since 1970>` sets it by hand the same way - how it was
tested, no network having been joined yet.

## 2026-10-11: WiFi for the T-Deck Pro, set up in Internet Setup

host/HostWifi.h (a provider and its natives) and the board's provider,
`src/host/esp32/main/tdeck_wifi.cpp` (networks remembered in NVS, the
strongest remembered one in range joined); Internet Setup's Host network
setup has a Wi-Fi line and slip (comms/host/HostLink.ns: scan, password,
Join, Forget) on a host with WiFi - tested on the desktop with
`NEWTON_FAKE_WIFI` (ctest host.NewtonWifiSetup).  To make room,
`HOST_LARGE_STATIC` moves the tree's six largest statics to PSRAM on the
board.  The panel and touch follow the Newton turned to landscape (which
Internet Setup needs at 240x320).  The board's console answers `!shot`
(what the panel shows: tools/tdeck/panelshot.py), `!prof` and `!reset`
itself, whatever the Newton is doing.

## 2026-10-11: A 32-bit build in the tests

`tools/host/wsl32.sh` builds the 32-bit x86 flavour
(`src/cmake/zig-x86-linux.cmake`, the ESP32-S3's ILP32 layout) inside WSL
with zig put into `tmp/`, and runs the whole ctest suite on it; the
toolchain file tells the build it runs its own programs there
(`NEWTON_TARGET_RUNS_HERE`).  All 425 pass, after: `ResampleFiltered`'s
interpolation shifted unsigned where the ROM's `asr` is signed (right at
64 bits only by accident - sound.ResampleFiltered, sound.PlaySound);
`memcpy` from nil in `MakeString` and `THostStore::SetObjectSize` (zig's
undefined-behaviour checks); test_Ink's decoder with `fBitCount` unset;
host.NewtonHostSettings losing TCP 3679 to the other newtons ctest runs
at once (Linux has no Windows-style `SO_REUSEADDR`); the ipps tests
registered only with a TLS library.  The comms failures seen by hand were
programs run without `tools/dock/mnp.py`, their desktop end.
(`docs/host-lp64.md`, "The 32-bit build under WSL".)

## 2026-10-11: The T-Deck Pro starts in 3 s

The OS up 3.2 s after the boot starts, from 61.7 s.  A sampling profiler
of the Newton's core (`src/host/esp32/main/tdeck_profile.cpp`, the
ESP32-S3's pc recording read from the other core; `tools/tdeck/profile.py`)
found: C++ exception tables searched linearly at every throw (Espressif's
libgcc sorts them only when asked: `_Unwind_SetEnableExceptionFdeSorting`;
22 ms a throw, now 62 µs - 78% of the boot); `FindRExHeader` scanning the
image at every call (packages/ROMPackages.cpp remembers); native functions
and ARM glue registered by comparing each name with every entry
(frames/NativeFunctions.cpp, armcpu/PackageNativeCPU.cpp: hashed).

## 2026-10-11: The T-Deck Pro's store on its own flash

The board's `store` partition (4 MB) is the Newton's internal flash: the
ROM's flash store on it, kept between starts (an entry reads back after a
reset).  hal/host/HostFlash.h gained a backing - a flash read in place and
written through callbacks, there being no room for the desktop's copy in
RAM (test: stores.FlashStore runs its scenario on one);
`src/host/esp32/main/tdeck_store.cpp` maps the partition, writes and
erases it from a task with an internal stack, and refreshes the mapping's
cache itself (ESP-IDF's refresh missed it: written words read back
erased); host/HostStores.cpp asks HostFlashExisted whether the flash was
used before.  serialcapture.py's `--reset` works again (RTS changes sent
with DTR, as esptool does on Windows).

## 2026-10-11: The T-Deck Pro's panel, touch screen and keyboard

`src/host/esp32/main/tdeck_panel.cpp` shows the Newton's display on the
e-paper panel (partial refreshes over the changed rectangle, full ones for
new pages and a clean-up); `tdeck_input.cpp` makes the touch panel the pen
and the keyboard the keyboard (the owner's layout), through
host/HostKeyboard.cpp's shims, which the board now builds
(`HostKeyboardSendKeys` factored out for its services loop).  The panel's
set-up was found with a webcam on the board (`tools/tdeck/camshot.py`,
`panelprobe.py`): the maker's way, with the controller reset before every
refresh (docs/host-tdeck-pro.md, "The panel, the touch screen and the
keyboard").

Bugs found on the way:
- **views/Commands.cpp**: a command's pointer parameter came back shifted
  down by two on a 32-bit host whose heap is above 0x20000000 (tapping a
  button crashed the ESP32-S3); the Refs kept as addresses are remembered
  now (test views.Views).
- **system/SystemNatives.cpp**: `ExtendedGestalt`'s first buffer was
  `malloc(0)`, nil on newlib - every extended Gestalt answered nil (the
  Extras drawer threw); and the board wraps `malloc` so that 0 bytes is a
  block.
- `tools/tdeck/serialcapture.py`: `--send-file`, `--after ""`, a write
  timeout, the port opened without resetting the board.

## 2026-10-11: The OS booted on the T-Deck Pro (milestone B)

`src/host/esp32` boots the OS on the owner's T-Deck Pro: the task
runtime's threads are FreeRTOS tasks (48 KB stacks in PSRAM, on core 1),
the newt world comes up at 240x320 one-bit with the store in RAM, and the
kernel services task hands each line typed on the USB console to the newt
world as a `'host/'eval` event, whose result is printed - `2 + 3;` is 5
in a millisecond.  Up in 62 s (kernel 10 s, newt world 17.5 s, the rest
the built-in applications); 29 KB of internal RAM and 2.6 MB of PSRAM
left.  The baked image is now mapped at a fixed 0x3d000000.

Bugs the board found (`docs/host-tdeck-pro.md`, "The OS booted"):
- **Reconstruction**: `TObjectManager::MonitorProcGlue` dropped
  `MonitorProc`'s result (x86 and the ARM kept it in the result register
  anyway; Xtensa's windowed registers did not - every object request
  failed); `TNSConfigServer` wrote one byte past its end (the 4-character
  conversion's terminator) - both fixed, the desktop suite unchanged.
- **Host runtime**: a catch inlined into a FreeRTOS task's entry function
  is never reached (`Trampoline` now `noinline`); a self-deleted static
  task's memory was freed while FreeRTOS's idle task still used it.
- `hal/host/HostSockets.cpp` builds on lwIP; `Reset` prints a backtrace
  on the board; `tools/tdeck/xtensa_compile.py --warn` lists warnings
  matching a pattern (no function falls off its end).

## 2026-10-11: NewtonScript on the T-Deck Pro (milestone A)

`src/host/esp32`: an ESP-IDF application built with PlatformIO - 650 of the
tree's sources in one component (`tools/tdeck/idf_sources.py`), a board
side and a Newton side, the task runtime's entry points for one task - runs
NewtonScript on the owner's T-Deck Pro with the ROM's objects mapped from
flash as a baked image (11 ms to bring up) and the prompt on the USB
serial port.  13 symbols had to be supplied; the tree changed only in
`hal/host/System.cpp` (an ESP-IDF branch), two includes made to name their
directory, and the baked layout check (Xtensa pads the header's end).  The
build had PlatformIO's quirks to get round: objects named by file name
alone, flags sorted and split, include order lost.  Measured: a loop
~120x, string-making ~500x, a sort ~80x the 32-bit desktop build's time.
Flashing: esptool's stub sometimes stops answering after the program has
run, cleared by taking power off the board.

## 2026-10-10: the T-Deck Pro, continued - spike, Xtensa, budget, baked image

On the owner's T-Deck Pro (a V1.0, quad PSRAM): a PlatformIO/ESP-IDF
spike (`tools/tdeck/spike`) drove the panel from the UC8253 datasheet
(full refresh 3.08 s, fastest OTP waveform 0.65 s; the image shown is
DTM1's - sending it to DTM2 showed the previous frame, which cost an
evening's blank screens; never deep-sleep it, there is no reset line),
measured touch (panel pixels, within ~2 mm) and memory (a cache miss ~1 us
from PSRAM, ~2 us from flash - the largest risk), and read the keyboard
with the owner's own layout.  `tools/tdeck/xtensa_compile.py` compiled
674 of 678 files with ESP-IDF's GCC (two GCC-only fixes: duplicate
`ULong32` typedefs, a constructor in an anonymous union).  `newton
--kernel-heap`/`--task-stack` and `NEWTON_MEMORY_REPORT` sized and
measured a device budget: a 2 MB kernel heap with a 512 KB NewtonScript
heap passes both walkthroughs (`tools/tdeck/devicerun.sh`).  The baked
object image (`newton --bake-objects`, mapped read-only by `--objects`)
puts the ROM's objects in a file mapped where it was baked: 5.4 MB at 32
bits in place of 9.4 MB of RAM, and both walkthroughs pass on it - so
nothing writes to a ROM object.

## 2026-10-10: a small device investigated - the T-Deck Pro (branch tdeck-pro-investigation)

The owner asked whether the reconstruction could run on something as
small as the original - a LilyGO T-Deck Pro (ESP32-S3, 8 MB PSRAM, 16 MB
flash, a 240x320 e-paper, a keyboard).  Measured on the development
machine (`docs/host-tdeck-pro.md`): a 32-bit ARM `-Os` build is 4.7 MB; a
boot reaches 5.24 MB of the kernel heap, 4 MB of it the object heap with
120 KB used; the walkthrough runs with a 1 MB object heap; task stacks go
no deeper than 24 KB at `-Os`.  The store held whole in RAM and the ROM
objects read and converted into RAM are what a device must do otherwise.

The tree had never been built for 32 bits.  It compiled but for one call
(`recognition/Areas.cpp`, `nil` for an integer); zig places 32-bit
programs at 0x10000, below `kROMCodeLimit` (the reMarkable's trap - the
new toolchain files link at 0x08000000); and an `-Os` build jumped into
its heap destroying its first port: the ROM's `bic #3` on a destructor's
address (`CallDestructor`, `TDoubleQContainer`) and native function
pointers kept as raw Refs both need four-byte-aligned functions, which
x86 gives at -O0/-O2/-O3 but not -Os - every build now has
`-falign-functions=4`.  Found with two additions to the crash tools: the
handler names the instruction on 32-bit Linux and prints the stack's
return addresses when the fault is a jump outside the program, and
`whichfunction.py` reads 32-bit and non-PIE ELF.  New: `src/cmake/zig-x86-linux.cmake`,
`zig-arm-linux.cmake`, `tools/host/stackdepth.sh`, `codesize.py`.

At 240x320 the OS boots and draws, but Setup will not open in portrait
or rotated; the applications' layouts are the largest unknown.

## 2026-10-10: the host's own fonts (branch host-fonts, merged)

The owner asked what it would take for the Newton to use the host
system's fonts; the investigation found the font engine already has the
seam (`OpenFont` hands ink words to a second engine before its cache) and
the ROM's font menus list whatever is in `vars.fonts`.  The owner chose a
host-provided rendering engine, optional, for giving users more fonts,
with anti-aliasing left for later but not to be designed out.

Built: `qd/HostFonts.h` (the provider interface; glyphs carry their depth,
one bit or eight bits of coverage), `qd/HostFontEngine.cpp` (the engine
`OpenFont` calls for a family frame with a `hostFont` slot - the face
nearest the one wanted, the rest synthesised; opened at the exact size;
glyphs cut to the slab's bounds, since `DrTextChunk` trusts the font for
columns; missing characters from the system font; a face and glyph
cache), the families put into `vars.fonts` as `|Name.host|`; the Windows
rasteriser over GDI (`host/win32/HostFontRaster.cpp`, hinted one-bit
glyphs) and its provider (`host/HostFontProvider.cpp`); the Host panel's
"More fonts from the host" and `NEWTON_HOST_FONTS`.  ctests `qd.HostFonts`
(a made-up provider of boxes: every host) and `host.NewtonHostFonts`
(Windows: four families picked in the Styles slip).  `docs/qd/host-fonts.md`.

Then the Host panel's "Choose fonts...": every family the host has in the
ROM's protoTextList with several selections, those ticked put into the
font menus at once and kept in the panel's entry (`fontFamilies`), Usual
going back to the host's ten.  The list stays empty unless its user calls
`SetupList` once the view has its box - the ROM leaves that to whoever
uses the proto (the Network Printers panel does it in its refresh).
ctest `host.NewtonHostFontChooser` does it with the pen.

## 2026-10-06: the ROM's known bugs fixed, switchable (branch fix-rom-bugs)

The owner asked for every known ROM bug to be fixed, harmless and
debug-only ones included, with the ROM's behaviour still there to compare
against.  Each fix sits beside the faithful port behind `RomBugFixed()`
(`src/host/RomBugs.h`): fixed by default, `NEWTON_ROM_BUGS=1` for the
ROM's behaviour; NewtonScript in `romsrc/` asks the same switch through a
global `RomBugFixed()` (`docs/rom-bugs.md`).  `analysis/rombugs.py` lists
the sites (`docs/rom-bugs-list.md`), ctest `tools.RomBugs` checks every
file that marks one fixed asks the switch.

366 sites, 365 fixed: one is kept on purpose - DES's parity bits ORed into
the key (`utility/DES.cpp`), because a store's password is kept as those
bytes and a corrected key would not open a store a real Newton protected.
Some sites turned out not to be bugs and were relabelled ROM QUIRK
(CommManager's SetDevice stamping the connect time, the DDK says it should;
Class 2 fax's '0' when no rate is common) or had a wrong comment
(XrPostCalc's ReturnZeroIfDoubleSkip compares equal at its own entry).
In a few dozen places the host had already substituted what the code
meant for the ROM's garbage (an unwritten register, a read past a block);
those are marked fixed with both paths one.  The LZ coder's last block
can only be partly fixed: the format stores no length, so a copy spelled
by the padding's zero bits cannot be told from a real one (2282 of 2305
sizes round-trip exactly, against the ROM's 2229).

Changes a user would see with the fixes: a desktop can cancel a backup;
an interrupted flash erase is finished at start-up instead of wiping the
store; a 'form part on a card installs; the mu-law coder clips loud
samples; ink-word pictures play back; 32-bit colour shrinks to readable
gray; the alert's 2-bit text is legible; IrDA discovery ends; a failed
SCP load no longer leaves every later one busy; PostScript keeps a
negative number's sign; book search finds "ab" in "aab"; StringRightTrim
trims.  The shape recogniser now uses its small-step runs (RSmallDists),
so a corner counts as sharp only where the pen slowed down: test strokes
drawn at an even spacing were given a hand's slow-down at corners
(test_ShapeDomain, penhelpers.ns, traced.ns), and a shape drawn with a
mouse at constant speed may now come out rounded.  The dock session's
stray 'rtst' header is gone (tools/dock/dock.py takes either;
host.NewtonDockSession.romBugs keeps the ROM's).

Done by seven agents, each in its own worktree on a group of areas, merged
one by one.  Tests that pinned a bug now pin it under
`SetRomBugFixed(false)` with a test of the fix beside it; host demos that
differ have `.romBugs` variants.  ROM QUIRK comments (about 220) are not
bugs and are left as they are.

## 2026-10-06: the unistroke engine in the built-in help

Two topics in the help book under Write and Draw: "Write with unistrokes"
(turning it on, a stroke a letter from the dot, the letters' picture) and
"Write numbers and commands" (the digits and the four command strokes,
and what they do).  The book is laid out in advance, a page per topic,
and its reader does not scroll ("This application does not support
scrolling" on the down arrow), so what was planned as one topic over two
pages became two topics.  The pictures are PICTs of a 1-bit bitmap like
the help's own, drawn from the classifier's templates by test_Unistroke
--pict with a 5x7 font for the labels; the first try's last row of
letters sat under the Topics button and the commands' five-letter labels
ran together, so the cells are 28 pixels and the labels three letters.

## 2026-10-06: the engines in Setup, with an example drawn (branch hwr-engines)

The owner asked for the unistroke engine on the Setup assistant's
handwriting page, with an image like printing's and cursive's.  Setup's
"Describe your Handwriting" page is the same letter-set box as the Prefs
slip (ROM magic pointer 506), and its image is the example word under the
buttons, "one two 123" as per-letter bitmaps (`wordBits`).  Now that the
working tree's romsrc/ may change, the box does it itself: the cluster
adds a button per engine, the box grows a row each, and the example draws
the chosen engine's own - for the unistroke engine "one two 123" in
Graffiti strokes, drawn from the classifier's templates, a dot where each
starts.  The runtime patch only grows the Prefs form (or, on --rom, does
everything as before).  On the way: romsrc.py made new maps with flags 0,
so the edited cluster - a frame with a _proto - inherited nothing and
Setup stuck on the page with kViewErrNoViewClass; a map with _proto now
gets kMapProto (4).  The runtime patch's test for the romsrc box used
HasSlot on a frame that only protos to it and put the button in twice;
the demo now checks the button is there once.  host.ROMSourceOriginal
(the fidelity walk's original tree) builds the tag too, like
host.ROMSourceCommitted.

## 2026-10-06: the unistroke engine reads Graffiti (branch hwr-engines)

The owner wanted the unistroke engine as close to Palm's Graffiti as
possible, since many people already know it.  recognition/Unistroke.h
compares a stroke with a template per character, drawn as the Graffiti
card draws it (40 resampled points; figures stretched to the square,
straight strokes kept at their aspect so their direction counts); the
engine makes each stroke a unit of its own, closed at once, and the host
engines' recogniser types its reading at the caret with PostKeyString,
so space, backspace and return are keys.  The first try typed every
character and also left an ink word beside it: a recogniser that answers
no command leaves its unit's strokes to the arbiter, which inks them -
HandleUnitList now claims a unit a host engine has typed
(gHostUnitTyped).  Digits that share a shape with a letter (0/O, 1/I,
5/S) are read by the field's input mask, Graffiti's number area having
no Newton equivalent.  Punctuation is NOT YET: its shift is a tap, which
never reaches a recogniser.  ctests recognition.Unistroke,
host.NewtonUnistroke ("Hello world" written stroke by stroke); the
reference card docs/recognition/unistroke-card.svg.

## 2026-10-06: more word recognisers, chosen from the Handwriting slip (branch hwr-engines)

The owner wants handwriting engines beside Rosetta and ParaGraph -
first a Graffiti-style unistroke reader and a neural one over ONNX
Runtime - chosen from the Newton's own Handwriting Recognition slip.  The
framework is in (docs/recognition/engines.md): a table of host engines
(recognition/WordEngines.h), each a TWRecognizer registered under its own
interface name (THostWordEngine, so the ROM's "any TWRecognizer" still
finds Rosetta) and driven by a TWRecDomain of its own type, installed
asleep beside the ROM's; the choice is userConfiguration.hostWordEngine,
put in force by ReadCursiveOptions after the letter set's recogniser, and
the letter set itself stays the ROM's - a value above 4 would reach
ParaGraph's AllocLearnInfo, which fails for it, sleeping or not.  The
slip is patched at boot (host/HostWordEngines.ns registers a copy of the
form whose levels proto to the ROM's, a radio button per engine), so it
works booted from the ROM image as well and romsrc stays the ROM's.
'UNIS' groups strokes and answers ink until its reading is written.
ctest host.NewtonWordEngines.  On the way: remote writing puts a word
after an ink word on the same line, so the demo's "to" came back as
"<ink> to".

## 2026-10-03/04: colour (branch colour)

The owner had heard that the Newton OS had some colour support.  It has an
API: NewtonOS 2.1 takes colours everywhere - PackRGB, colour and dither
patterns, font colours, colour-table and 16/32-bit direct-colour bitmaps,
colour pictures - and draws each in grays through RGBtoGray at the
screen's depth; the ROM's own data has none, and its drawing stops at four
bits (StretchBits has no eight-bit routines, DrTextChunk and the gray
pattern makers stop at four), so an eight-bit screen showed no text or
icons (`docs/qd/colour.md`).  The host now has an eight-bit screen that
equals the four-bit one (ctest `qd.Stretch8`), and on it a colour screen
(`--colour`, or the Host panel's "Colour screen (next start)"): a palette
whose 0 is white, 255 black, 17v the four-bit grays and 255-i the
complement of i, RGBtoGray/GrayToRGB at eight bits answering its entries,
colour bitmaps made palette entries in StretchBits, the windows showing it.
ctests `host.NewtonColour` (fills, text, a dither, an inverted colour, 32-
and 16-bit and colour-table bitmaps, all checked on the screen),
`host.NewtonColourPref.set`/`.kept`, and `host.NewtonNetHopperColour`:
NetHopper 3.2's own GIF decoder keeps the GIF's colour table, so a colour
GIF on a web page shows in colour (`tools/imaging/gifwrite.py`).  Open:
Newt's Cape's JPEG converter declines an eight-bit screen (-80103); the
windows in colour not yet seen.  Full ctest 418 of 419 (AlignPen.restart
as on main).

## 2026-10-03: the reMarkable window sends only what changed (branch perf/drawing)

The owner asked for only the changed parts of the screen to go to the
panel.  The window already compared the display with what it last sent,
but sent all of it as one bounding rectangle; `host/remarkable/
ChangedRects.h` finds up to eight tight rectangles (16-row bands, 64-pixel
blocks, merged where they overlap or waste under 2048 pixels), each
painted from the shown copy and sent on its own (ctest
`host.ChangedRects`: 400 random scenes, every changed pixel covered, none
overlapping, shown equal to the display).  Under the qtfb stand-in the
boot to Welcome sent the bars and lines of text instead of a whole
screen: 3.5 M framebuffer pixels against 5.6 M.  The trace counts the
area sent against one rectangle a frame; `qtfbserver.py` counts the pixels
the updates name.  Installed in AppLoad's Newton app.  (The qemu sysroot
in `tmp/rmpp-study/qemu` lacked Ubuntu's `/lib -> usr/lib` link; made in
WSL.)

## 2026-10-03: the drawing work on the reMarkable (branch perf/drawing)

Main's and the branch's Release cross builds run headless on the Paper
Pro: at the app's 810x1080 a Notepad redraw 33.3 ms -> 4.8 ms, Dates
54.8 -> 6.0; at 320x480 6.8 -> 1.9; opening and closing applications
(drawbench) 14% less wall time; the ROM's scripts 3.6 s -> 1.4 s
(`docs/host-remarkable.md`, "Drawing speed on the tablet").  Profiling
there: `tools/remarkable/rmsample.c` (built by `build_probe.py`) sends
newton's own sample signal to its running threads, and
`tools/host/linuxsample.py --samples FILE --exe ELF` names the file
offline (`tools/host/stackreport.py`, now shared with `profile.py`); the
tablet's profile has the desktop's shape (the A53 about 20x slower at
everything).  The branch build is in AppLoad's Newton app; "Newton
(before)" and "rmprobe" removed at the owner's asking.

## 2026-10-03: the view system and the interpreter (branch perf/drawing)

`tools/host/profile.py --walk` takes exact stacks (dbghelp's StackWalk64
over the image's unwind tables, frames named from the PDB, only threads
that have run since the last look) and prints what a function's time went
to (`--callees`) and where it was called from (`--callers`), from a live
process or saved stacks (`--save`/`--load`).  It showed the interpreter
itself under 10% of a redraw - the views' scripts spend their time in the
drawing natives they call - and three costs fixed: `FindOffset`'s cache
1024 entries (generation-cleared) where the ROM's 32 missed so often that
the map search was 9.6% of a redraw (0.9% now); `UnsafeSymbolEqual`'s
hash compared first; `DrawArc`'s whole-shape regions kept (round
rectangles 12% -> 6%).  10000 redraws: Notepad 122 -> 100 us each,
Extras 191 -> 156, Dates 163 -> 136.  Found on the way: `AddSlot` writes
into the FindOffset cache itself with the cache's index formula, so the
first try (a new index in FindOffset only) left a stale "no such slot"
and the compiler threw building `romsrc`.  ctest 414 of 416:
`host.NewtonAlignPen.restart` as before; `armcpu.NewtHack` failed 3 times
in about 30 (fixed delays and taps on a random game map; 19 passes in a
row after).

## 2026-10-03: drawing speed, round two (branch perf/drawing)

Measured first with a new benchmark of nothing but whole-screen redraws
(`demo/redrawbench.ns`) and `profile.py`: the blitter was 43% of a
redraw, and counting its calls by kind showed some 4,300 blits a redraw,
half of them `DrawLine` stamping a one-pixel pen through `RgnBlt` at every
pixel, and 88% of the pixels a few large pattern fills done a pixel at a
time.  `DrawLine` now draws a run along a row (column) as one rectangle
(the same pixels for every mode but xor with a pen bigger than a pixel,
which still stamps); `BlitPixelsFast` works a byte at a time - the
source packed at the destination's phase, the masks read from the scan
words and kept while `SeekRgn` says they are unchanged, the gray "or"
through a table of each byte's non-white pixels; the row buffer is on the
stack; and natives are found by hash rather than searched.  2000
redraws: Notepad 1219 -> ~240 ms, Extras 1344 -> ~395, Dates 1891 ->
~330 (`docs/qd/README.md`, "Drawing speed").  `qd.Blitter` now draws
straight lines, a pattern wider than 64 pixels, and `RgnBlt` between
depths with the port at a third, which the old fast path's paths had
never been checked by: an error planted in each of eleven paths shows in
20 to 233 of 240 scenes.  The blitter was 43% of a redraw's profile and
is 12%.  Full ctest on RelWithDebInfo: 414 of 416; found on the way,
neither from this work: `host.NewtonAlignPen.restart` fails on main's own
sources in a RelWithDebInfo build, and `host.NewtonATASupport.pull`
failed once under `-j 6` load (passes alone).

## 2026-10-03: release builds on GitHub; rmkit dropped

`.github/workflows/release.yml` builds Windows (zig), Linux x86-64 (clang)
and the reMarkable (zig's aarch64 cross build, an AppLoad application) on
every push to main and publishes them for a tag v* (`docs/releases.md`,
`tools/ci/`).  Every job's steps were run by hand first (Windows natively,
Linux and the reMarkable's cross build under WSL, the reMarkable archive
booted on the tablet), which found a cross build on Linux picking up the
build machine's OpenSSL and zig's linker crashing on CMake's linker
dependency file; Release builds for the tablet are stripped (7 MB).
rmkit is gone (the owner: it gave nothing qtfb did not): `RMKitPanel.cpp`,
`fetch_rmkit.py`, `-DNEWTON_RMKIT_DIR`, `package.py --rmkit`, and the
"Newton (rmkit)" app on the tablet.

## 2026-10-03: the Host panel - pickers, docking, the Marker, the screen size

The owner found the pen waveform's ghosting noticeable and asked for the
ink waveform to be chosen on the Host page, with the other settings: the
page now has pickers (`protoLabelPicker`) - Ink: Fast, Pen, Gray; Screen
(next start): 1x-4x, kept in `<store>.host`, the pen's calibration reset to
the factory one when the size changes (`gNewtHostBeforeCalibration`) -
and checkboxes for docking over the network (the serial chip's listener
closed and opened in place, `HostSerialChipSetListening`) and reading the
Marker directly (the qtfb panel opening and closing the device).  At the
owner's asking, only what applies is listed: a panel says what it can do
(`HasPenInk`, `HasDirectPen`), and a headless newton has no panel settings.
Checked on the tablet with `tools/remarkable/hostsettings-device.ns`; the
"Newton (pen mode)" app is gone, the picker does its job.

## 2026-10-03: the Host preferences panel

At the owner's request, a page in the Newton's own Prefs for the host's
settings, switched while newton runs and kept in the System soup
(`docs/host-settings.md`): beaming over the network (the IR chip's medium
changed in place, `HostIRChipSetPeer`), and on the reMarkable the pen
waveform (the "Newton (pen mode)" app's ufast, now a checkbox), a finger as
the pen, and a Clear ghosts button.  Found on the way: a Prefs page's
children set in its own `viewSetupFormScript` come too late (it opened
empty) - they are made at boot; the Prefs list keeps added pages in
alphabetical order, so the printers demos' fixed-position tap would have
opened Host - demos now find a row by name (`tapPrefsItem`).
`analysis/magicpointer.py` finds a ROM proto's `@n`.

## 2026-10-03: the reMarkable - landscape with the folio, smooth ink

On the tablet's new software (build 20260827) with AppLoad v0.6.0 the
Newton turns with the tablet - landscape (orientation 1) as the type folio
is attached, portrait again as it comes off - and the ink is smooth: the
Marker is read from its own device and mapped by a map learnt from
AppLoad's pen events (`remarkable/PenFit.h`), which on v0.6.0 with
supportsRotation came out the identity, as it should; in the pen log the
Marker's own 1-5 ms gaps outnumber the sub-millisecond ones 5171 to 3224
(through AppLoad, 60 to 681).  On AppLoad v0.4.2 the map had learnt that
version's turned and scaled window (a quarter turn at 1.334).  A pair far
off the fit is dropped rather than the map learnt again (five relearns in
78 s before).  `package.py` now makes rotation and the direct pen the
default (`--old-appload` for an AppLoad before v0.6.0).  The owner:
"that is much better".

## 2026-10-02: the reMarkable - the folio read directly, landscape at start-up

On the glass touch worked, but the folio typed nothing and the Newton stayed
a portrait picture on the landscape screen: the tablet's AppLoad (February
2026) predates rotation and passed no keys.  newton now reads the folio's
own device and takes it from xochitl (`remarkable/Folio.cpp`), and picks
landscape as it starts when the folio is attached
(`HostWindowPreferredDisplay`: a 2160 x 1620 framebuffer, the Newton booted
in orientation 1); AppLoad's rotation is an opt-in (`package.py --rotation`)
for a newer AppLoad.  Checked over SSH: the display 1080 x 810, the
keyboard found and taken.

## 2026-10-02: the reMarkable - the folio's landscape, touch, the keys

- **Rotation**: the manifest's `supportsRotation`; AppLoad's rotation goes
  to the newt world (`host/HostOrientation.h`: `hostDisplay:Turn` calls
  `SetScreenOrientation`), and the window draws the turned display into its
  portrait image turned to match and turns pen points back
  (`remarkable/PanelTurn.h`).  Ctests `host.NewtonRotation`
  (`demo/rotation.ns`, `HostDeviceRotation`) and `host.PanelTurn`.  Which
  sideways turn is which is reasoned from AppLoad's source, to be confirmed
  on the glass (`NEWTON_RM_TURN_FLIP=1` swaps them).
- **Touch** is the pen by default (one finger), with palm rejection: not
  while the Marker is down or within 800 ms of it, and a second finger
  cancels.
- **Keys**: the folio's punctuation (Qt sends the symbol typed, so each is
  the US key that types it), and the VK_OEM punctuation keys mapped to the
  Newton's on every host (`host/HostKeyboard.cpp`) - `- = [ ] \ ; '` and
  the backquote were missing everywhere.

## 2026-10-02: ConnectPassthruKeyboard and SendAbort

Two thin natives bound (1284 of 1326 answered):
`ConnectPassthruKeyboard(connected)` (`views/ViewExtraNatives.cpp`) sets
the root's passthru keyboard flag through the already reconstructed
`TRootView::ConnectPassthruKeyboard`, so KeyboardConnected and
KeyboardActive answer with it (`views.ViewExtraNatives`); `SendAbort()`
(`newt/NewtWorld.cpp`) is the ROM's empty stub answering nil, called by
a StopIO method after it sets ioStopping (`newt.Newt`).  The other 42 are
AppleTalk/NBP and its zones, the online services and eWorld, and the TV
remote's infrared.

## 2026-10-02: the reMarkable - lag, full-screen redraws, a crash

- **Lag**: the ROM's inker draws the live ink on its 50 ms idler (only the
  pen-down wakes it: `TResistiveTablet::TabPenEntry` is the one caller of
  `TBCWakeUpInkerFromInterrupt`) - faithful, ~48 ms median.  The window now
  draws the pen's line itself the moment each pen event comes (the pen
  overlay), the Newton's ink landing on it 50 ms later.
- **Full-screen redraws**: the window changed qtfb's waveform at every
  pen-down/up (~300 a session; AppLoad applies it to its whole window) and
  asked for a flashing full refresh every 4 screens of change.  Now one
  waveform throughout and no automatic full refresh.  rmkit on the Paper
  Pro goes through AppLoad's qtfb-shim, so cannot beat qtfb; its pen now
  works (an eraser test, and its reMarkable 2 axes undone).
- **A crash in the shape recogniser** on a long rising line, all four apps:
  `TVStrTail` takes the middle point between the last corner and a break
  past the table's end (0xffffffff), ~2^31 points on; the ARM's 32-bit
  address arithmetic wrapped it back into the stroke, a 64-bit host read
  16 GB away.  The index is now wrapped as the ARM's address is
  (`recognition/ShapeKeyPoints.cpp`); ctests `host.NewtonLongLine.320x480`
  and `.810x1080` (`demo/longline.ns`, the Notepad reading text and
  shapes).
- `NEWTON_RM_PENLOG` records the pen as the Newton got it; `HostPenReplay`
  plays it back on any host (`host/HostPenReplay.h`).

## 2026-10-02: Newton OS on the reMarkable Paper Pro

The owner asked for a port to the reMarkable Paper Pro using rmkit
(branch `rmpp`; the record is `docs/host-remarkable.md`, the HiDPI study
`docs/host-hidpi.md`).

- **The tablet**, probed (`tools/remarkable/rmprobe.c`): i.MX 8M Mini,
  Codex Linux 5.5 / software 3.25.1.1, glibc 2.39, no `/dev/fb0` - the
  panel is DRM, owned by xochitl; third-party programs get it through
  xovi's AppLoad and its *qtfb* protocol (socket + shared memory, pen,
  touch and keys back).  rmkit (MIT) knows only the rM1/rM2 and works on
  the Paper Pro only under AppLoad's qtfb-shim.
- **The cross build** (`src/cmake/zig-aarch64-linux.cmake`) found three
  host bugs: a non-PIE program's functions sit below `kROMCodeLimit` and
  every host native was taken for a ROM one (a To Do alert over Welcome) -
  built PIE; libc++'s `<thread>` after the Newton headers finds
  `intl/Locale.h` when building for Linux on a case-insensitive disk -
  newton.cpp's malloc thread a pthread; `mallinfo2` is glibc 2.33's.
  Headless on the tablet newton boots to Setup in ~3 s, the screen
  byte-identical to the Windows build's.
- **The window** `src/host/remarkable/` over qtfb (own client) or rmkit:
  changed rectangles only, the fast waveform with the pen down, a settle
  and a full refresh to clear ghosts; tracing (`NEWTON_RM_TRACE`,
  SIGUSR2 snapshots); SIGTERM (AppLoad's close; rmkit's handler aborted
  newton) ends the run cleanly.  Tested first against `qtfbserver.py`
  under qemu-user, then on the glass: the owner went through Setup and
  wrote in the Notepad at 2x (810x1080).  The Marker arrives at ~400
  events/s; pen event to ink update median 48 ms, p90 58 ms.  1:1
  (1620x2160) is too small to use and wraps the pen: **a tablet sample
  holds 11 integer bits, no coordinate over 2047**.  The rmkit variant
  draws but gets no pen yet.

## 2026-10-02: a 64-bit NewtonScript - newton64 beside newton

The owner asked what a "fully 64-bit" NewtonScript would take
(`docs/frames/64bit-study.md`, branch `ns64-study`; a spike on
`ns64-spike`), then chose a compile-time flavour with every boundary kept
32-bit.  `NEWTON_NS64` (CMake option, off) makes an integer as wide as a
Ref less its tag, 62 bits; the faithful build is unchanged and stays the
oracle.  `cmake --build <build> --target newton64` builds the tree a
second time in `<build>/ns64` and puts `newton64`/`newtonscript64` beside
`newton` (`-DNEWTON_BUILD_NS64=ON` every time).  The write-up is
`docs/frames/64bit.md`.

- **S0** the switch: `MAKEINT` (the `objects.h` sync patch) and the
  interpreter's `WordRef` and multiply/divide fast paths keep the Ref's
  width; `RINT` answers a `Long` in both flavours.  NS64 261/402.
- **S1** the host's own 30-bit assumptions: a command's parameter told a
  host pointer from a number by its width (122 failures - every tap);
  `AddressToRef`/`RefToAddress` now a plain integer, `CoerceToInt` a
  `Long`, the shifts and the NIE's fast paths.  388/402.
- **S2** one narrowing policy at the 32-bit boundary (`frames/NarrowRef.h`):
  NSOF, store objects, `_uniqueID`, soup 'int keys, armcpu's `ToARM`, dock,
  endpoint and marshalled words - wrapped to the device's 30 bits by default
  (`NEWTON_NS64_STRICT` throws instead).  **A store bug the spike showed:**
  a soup key was cut to 32 bits and the entry to 30, so the alarm queue and
  NetHopper's request queue looked for entries under keys they were not
  kept under.  394/402.
- **S3** what a script sees: literals to 2^61-1, `ExtractLong`, whole reals,
  number text; per-flavour expectations rather than deleted tests.  A
  device `ULong` stays sign-extended - the NIE answers a failed DNS lookup
  -60791 through a `'ulong` field.
- **Time is 64-bit aware** (the owner's decision): `TimeInSeconds` the true
  count.  The ROM's one comparison of a stored time with a live one is the
  alarm queue (`SetNextAlarm`: every alarm was due the moment it was added,
  the Clock timer never rang and NewtHack's dungeon changed); under NS64
  the host reads the stored key by the year-2010 fix's congruence
  (`HostWidenTimeInSeconds`).  402/402.
- **S4** Windows' 32-bit `long`: `analysis/ns64narrowing.py` over a
  `-Wshorten-64-to-32` build, 790 sites down to 424 (365 `long` locals taken
  from `RINT` made `Long`; a script's length for an allocator through
  `LongArg`, which throws rather than cut it small).  402/402.
- **One store for both**: `tools/host/sharedstore.py` (ctest
  `host.NewtonSharedStore`) uses one store file with newton, newton64,
  newton, newton64 strict and newton in turn; the word hints and the
  byte-order flag never change, and a value newton64 wrote wider than 30
  bits reads back in newton as the device holds it.
- S5 (objects over 16 MB) not done: the frames heap is 4 MB.

## 2026-10-02: beaming over the network (the LAN medium)

The owner asked for one newton to beam to another on the same network
without knowing its address.  `newton --ir-lan [PORT]` is a second medium
for the host IR chip beside `--ir-peer`'s TCP connection: a UDP multicast
group (239.255.78.119, port 3681, TTL 1, joined and sent on every IPv4
interface - multicast rather than broadcast for the reasons in
`docs/comms/README.md`, "Beaming over the network").  A datagram is a burst
of (modulation, byte) pairs behind the sender's instance, a sequence number
(duplicates from several interfaces and late datagrams dropped) and whom it
is pointed at.  Nothing above the chip changed: the probe, IrDA, Sharp IR
and the sniffer all beam over it as they are.

- **Who answers.** IrDA addresses its SNRM, so of two receivers only the
  one discovered first connects.  Sharp IR addresses nothing, and over a
  collision-free medium both receivers took the note.  The medium now does
  what pointing a MessagePad does: a newton faces the first it hears and
  hears only it, five seconds' silence ending that.
- **A host bug found: every newton drew the same random numbers.**
  `UserBoot` seeded `rand()` with 1 where the ROM seeds it with the clock's
  seconds, so every newton's IrDA device address was the same and two
  receivers both answered an SNRM - the sender then fell over a ROM bug
  (`TIrDATool::StartOutput` completing a put before storing its buffer,
  kept).  The seed is the ROM's now, with the process id mixed in
  (`GetMachineRandomSeed`, DEVIATION; `NEWTON_RANDOM_SEED` repeats a run,
  and `host.NewtonAppNewtHack`, whose walk depends on the dungeon the
  numbers make, sets it to the old 1).
- **Loss.** `NEWTON_IR_LAN_LOSS=10`: IrDA unaffected, Sharp IR once needed
  the send repeated.
- **Two machines.** A newton on Windows and one in WSL 2 beam both ways
  over the WSL adapter.
- **Tests:** `hal.HostIRChip` (three chips on the medium) and six ctests
  `host.NewtonBeamLAN*` (`tools/host/twonewtons.py --lan`, `--third`).

## 2026-10-02: signed overflow wraps (-fwrapv)

Three crashes had the same cause: ported ROM arithmetic overflowed, and the zig
toolchain's sanitiser stopped newton:
- Rosetta's `SegmentStrokeMinDistance` and `StrokePUD` (5a807fbb);
- the touch tones in `TDTMFCodec::Produce` (46bbdec3).

The ROM's C was compiled for an ARM whose adds simply wrap, so that whole
class is now closed: everything is built with `-fwrapv` (691c0802,
`src/CMakeLists.txt`; `-DNEWTON_WRAPV=OFF` to hunt overflowing sums).

- **Sanitiser:** its other checks stay (shifts, division, bounds).
- **Speed:** no cost. scriptbench, drawbench and inkbench were a little
  faster.
- **Tests:** 402/402 on Windows and 403/403 on Linux (clang 14).

It showed one test passing by luck. `test_LargeObjects`' cut-short stream
read its chunk length out of an uninitialised word, as the ROM's
`FillChunkArrayCompressed` does from a pipe that only says eof (a ROM
quirk, kept and commented). The test now uses a pipe that throws when it
runs dry. `docs/host-lp64.md` 'Signed overflow wraps'.

## 2026-10-02: why a Windows soak round was six times slower

Every soak step was slower on Windows (a card in and out 23 times,
writing 12, printing 9) with newton using a whole core: the soak's own
heap check called `getenv("NEWTON_HEAPDUMP")` once per block per walk,
and the Windows CRT's getenv takes a lock and folds case where glibc's
just scans (702efed9).  Read once now, as are the trace variables on
other hot paths (text drawing, every ARM call, every throw, sound).  A
6-minute Windows soak now does 29 rounds with the same step times as
Linux.  The idle task's sleep uses a high-resolution waitable timer on
Windows, so Newton timers fire when due rather than on the 15.6 ms tick
(not the cause, but kept).

## 2026-10-02: Linux memory over time

The remaining growth of a Linux soak (about 57 MB an hour) taken apart
with a new `tools/host/smapswatch.py` and `NEWTON_MALLOC_STATS` (a9b05fd4):
the null sound backend kept every sample ever played (about 18 MB an
hour of clicks, on Windows too) and now keeps a minute and counts the
rest; and glibc gave each of newton's ~20 task threads its own malloc
arena though only one ever runs - newton now asks for a single arena.  A
30-minute soak ends at about 116 MB and levels off.  On Windows, a
20-minute soak afterwards: private bytes flat at about 130 MB, threads
and the Newton heaps level.

## 2026-10-02: the ROM-free boot checked against the ROM, app by app

`tools/host/fidelity.py` walks 21 steps - the Notepad, each of the ROM's
applications opened and closed, the keyboard, the Action menu, three
Prefs panels, a new Names card, the Extras drawer - in a `--rom` boot,
a boot of romsrc built `--original`, and the default boot, and compares
the screens (c6a8d301, ctest `host.NewtonROMFreeFidelity`).  The ROM and
the `--original` build are identical at every step; the default boot
differs only where the built-in Newton Devices package adds an
"AppleTalk" entry to the Prefs list.  The walkthroughs pass on `--rom`
too.

## 2026-10-02: the second hour-long soak, clean

70 minutes with the Rosetta fix (a4a3379c): 59 rounds per newton, 118 IPP
print jobs, a beam every round; no crash, hang or heap damage; threads
and handles level, the frames heap level, private bytes +1 MB an hour.
The occasional "ton" not read was writing that landed on a slip a closed
app put up late (the Connection app's error, a PIN Entry notice) - the
soak now closes what is open first and writes again once.  The ioItem
frame printed after each print job is the ROM's own PrintObject (to the
debugger's serial REP on a MessagePad, to stdout on the host).

## 2026-10-02: a macOS plan; Linux task stacks given back

`docs/host-macos.md` plans a macOS host (a Cocoa window behind one new
seam, CoreAudio, `dns_sd.h`, the crash tools over Mach-O), and every
Linux-only POSIX spot now has a macOS branch, untried on a Mac
(5957bba9).  Found on the way: nothing ignored SIGPIPE, so a send to a
reset connection would have killed newton on Linux.  The thread-exit fix
under WSL (9bdb52f3): threads stayed flat, but each raw-exited thread left
its 8 MB stack mapped - 2.5 GB in 8 minutes; task threads are now
pthreads over stacks the runtime maps itself, a finished one joined and
its stack unmapped by the next thread made.  After: about 340 MB, roughly
flat.

## 2026-10-02: the soak test, and what it found

`tools/host/soak.py` (47a092d5) runs two newtons for an hour or more -
each round sweeps an app, writes and reads a word, puts a card in and
takes it out, prints over IPP and beams to the other - under
`NEWTON_HEAPCHECK`, sampling the heaps and the host process's threads,
handles and memory.  It found:
- a deleted task's host thread never ended, adding one or two threads a
  minute (about 600 an hour); it now exits (47570c67);
- `--headless` and `--limit` counted sleeps rather than reading the
  clock, so a 4-minute run took 5.5 and a limit past 582 s overflowed;
- a crash at 47 minutes in Rosetta: `SegmentStrokeMinDistance` added two
  pinned FixedMultiply results with a signed add the sanitiser stops,
  where the ROM's add simply wraps - a wrapping add now, as the ARM does
  (and in `StrokePUD`) (5a807fbb).
After the fixes over 47 minutes: threads steady at 22, handles level, the
frames and system heaps level, no heap damage, no hang.

## 2026-10-02: The Linux host's last gaps

- **A package dropped onto the X11 window** is installed, as on Windows:
  the window is an XDND (version 5) drop target (`host/x11/HostWindow.cpp`
  - XdndAware, XdndEnter/Position/Status, XdndDrop, the dropped files asked
  of XdndSelection as text/uri-list, XdndFinished).  `xdnddrop`
  (`src/host/x11/xdnddrop.cpp`) is a drag source for the test (ctest
  `host.NewtonWindowDrop`, skipped with no X display).
- **The crash-time tools.**  A host that falls over on Linux prints the
  faulting instruction (out of the signal's context) and the C stack
  (glibc's `backtrace()` through the signal frame) as image offsets, as on
  Windows; so do `NEWTON_TRACE_EXCEPTIONS=2` and `NEWTON_HEAPCHECK`
  (`host/HostCStack.h`).  `whichfunction.py` names an offset from the ELF
  symbol table.  `stacksample.py`/`profile.py` cannot read another
  process's registers without ptrace, which WSL allows only to a parent,
  so newton samples itself: a thread sent SIGRTMIN+3 appends its stack to
  the sample file (`tools/host/linuxsample.py`).
- **ALSA** built without root (the headers by `apt-get download` +
  `dpkg -x`) and played through WSLg's PulseAudio with the pulse plugin the
  same way (`docs/host-lp64.md`).

## 2026-10-01: The whole tree on Linux again

Built and tested under WSL 2 (Ubuntu 22.04, clang 14, X11, OpenSSL; no
ALSA), on WSL's own case-sensitive file system: all 394 ctests pass,
today's Windows-only work included (armcpu's protocol parts and kernel
glue, ATA Support, IPP and TLS, the restart through fork/execv, the X11
window's position, the screen task).  What it took:

- the newt world's idle timer: `(long) TTime::ConvertTo(kMilliseconds)`
  of a delayed action already due is four thousand million milliseconds
  on LP64 since `ConvertTo` gives the ARM's word, so no delayed action
  ran after the boot sound - 135 ctests; `(Long32)` in four places of
  `newt/NewtWorld.cpp`;
- `#include "Objects.h"` for `objects.h` in four files, and ctest
  `tools.IncludeCase` (`tools/host/includecase.py`) so that Windows
  catches it from now on; `test_Views` no longer includes `<string>`;
- `tools/host/httpserve.py`: a `.pkg` served as
  `application/x-newton-compatible-pkg` (Linux's MIME table says Apple
  installer XML, and Newt's Cape never offered to install it), and a
  status printed as its number before Python 3.11;
- `demo/card.ns` keeps its card in the build directory (`DEMO_CARD`):
  `tmp/` does not exist in a fresh checkout;
- a source file's CR LF read as two line ends on Linux (Windows' text
  mode makes it one), so a string literal across lines held two carriage
  returns per line (`host.NewtonAppNSBasic`): `TStdioInputStream::GetChar`
  takes CR LF as one;
- the watchdog took ATA Support's ten-second busy-wait on a pulled card
  for a stopped machine and printed the NewtonScript stack while the task
  still ran, damaging the heap (`host.NewtonATASupport.pull`, one run in
  four on Linux): armcpu's safe points call `HostTaskBusy()`.

`docs/host-lp64.md` has these and how to build under WSL.
## 2026-10-01: NS BASIC and NewtCard

The owner's two new fixtures used for what they are for (ctests
`host.NewtonAppNSBasic`, `host.NewtonAppNewtCard`,
`host.NewtonModalFromButton`): NS BASIC 3.61 runs typed and example
programs, its Visual Designer puts a button on screen and MAKEPACKAGE
makes a package that runs; NewtCard's stacks are unpacked by PackMan,
navigated, a field edited and a card added.  Host faults fixed: packages
in MacBinary (installed by the data fork, as the Mac installer does);
package parts packed to eight bytes (read by the ROM's own alignment
rule - every NewtCard stack had failed with -10401); stale absolute
addresses PackIt leaves in a stack's part frame (made declawed refs,
DEVIATION); `Floor`/`Ceiling` answering a real out of integer range, NaN
included, as the ROM does (a cast to long had crashed).  The apps' own
bugs kept: MakePkg divides by zero for a one-line program, NS BASIC 3.61's
serial check is (n-1000001) mod 23, NewtDraw needs Newton Works.  The
README now says the system boots without a ROM image.

## 2026-10-01: the "other" uncited ROM finished

418 functions (22.6 KB) down to 2 (28 bytes), both inside functions that
are cited but simplified (GetCStringFormat in TRichString::Verify,
SaveResource in TArray::Save); the last batch (7cee4e9d) included
StripPunctSymbols, dict_init, PtrToPtr, AL_Shell, ApplyKey, ContainsChar,
NoConversion and InitSound, with InitExternal and the exception-cleanup
procs counted as host stand-ins.  18703 citations, 76.47% of functions.

## 2026-10-01: The host restarts as the machine does

`Reboot`, `Restart` and the ROM's other callers of the reset vector used
to end the host's run.  Now `newton` runs itself again with the same
arguments (`src/host/HostRestart.h`; DEVIATION: a new process stands for
the jump to address 0), handing across in the environment what a warm boot
keeps in RAM - the reboot reason (Gestalt's `rebootReason`), the kernel's
copy of the tablet calibration - and opening its window where the old one
was; the stores are the same files, flushed first, and every host socket
is closed so the new run listens on the same ports (Windows: only the
standard handles inherited).  `HostRebootCount()` says which boot a script
is in; `NEWTON_REBOOT_LIMIT` (5; 0 ends the run as before).  armcpu's
`Reboot` glue goes to the kernel's own, so Kallisys's ATA Support, finding
its card pulled with a store mounted, restarts the machine with its reason
-1001007, and the new boot puts the card back and reads it (ctests
`host.NewtonReboot`, `host.NewtonATASupport.pull`; `docs/host-runtime.md`,
"A restart").

## 2026-10-01: NewtonScript in the Zed editor

`editor-plugins/`: a tree-sitter grammar for NewtonScript
(`tree-sitter-newtonscript/`), written from the ROM's own compiler - the
lexer's tokens (`src/frames/Lexer.cpp`), the yacc rules and precedences
(`docs/frames/grammar.md`) and the quirks `TCompiler::GetToken` adds (the
semicolons and commas it drops, so `; else` is one token here) - with
romsrc's `#hex` immediates and `@@` record lines; a 22-test corpus and
`check_repo.py`, which parses every tracked `.ns` file (all 7017).  Over it
a Zed extension (`zed-newtonscript/`): highlighting, brackets,
indentation and an outline, installed with "zed: install dev extension".

## 2026-10-01: the "other" uncited ROM, 22.6 KB to 1.6 KB

Worked down in five commits to 8747cae6: `TStyleSave::SetStyle` as the
ROM's (a style in force is left alone; a three-entry cache of which slots
each style frame has; the host had also cleared a level's scaling flag
the ROM never touches), the CS* ink layer (CSCompress, the expand group
into the ROM's 100-entry block, CSDraw, CSMakePathsGroup, the CIC
library's HWRFile* calls), the speller's C-string helpers, RewindLength,
QDSafeLock, and a dozen small glue functions, each where the ROM calls
it.  `coverage.py` counts a function that only branches to a
reconstructed one as an alias; new categories "public API the ROM does
not call" and "host stand-ins".  76.35% of functions and 87.5% of code
bytes cited.  392 tests.

## 2026-10-01: an ATA card unmounted, removed and put back

`host.NewtonATASupport.storerestart` now goes the whole way: restart,
read the entry, unmount through ATA Support's own slip, take the card
out, put it back, wait for the package to mount it again, read the entry
again (968d9a14).  `ToObject(nil)` answers nil as the ROM's does.  Next:
the host's Reboot - pulling a card whose store is mounted makes ATA
Support reboot the machine, which the host has only ended the run for.

## 2026-10-01: the object file's stamp; the "other" uncited ROM, batch 1

- The object file carries its builder's stamp (a SHA-256 of romsrc.py
  and the modules it builds with), and newton/newtonscript refuse one
  built for a different newton with a message saying how to rebuild
  (b59fa45a, ctest `host.NewtonObjectsStamp`) - so a relink that failed
  while newton ran can no longer leave an old program booting a new file.
- About 1.5 KB reconstructed and called where the ROM calls them
  (ArrayRemove/Pop/IsEmpty, To/FromObject on a binary,
  SetFontFace/Family, CommonAddView, SetRectFrame, TableLookup,
  MoveToFirst, UnevenDivide, AddTabStop, the ink codec's
  EncoderClose/DecoderClose), seven reclassified (3b446cb8).  Two ROM
  behaviours the tests now expect: ArrayRemove leaves the slot nil once
  its last element goes, and Decode answers what the sink said at the end
  whatever the run did.

## 2026-10-01: an ATA card mounted as a store, by Kallisys's own driver

ATA Support, all its own ARM code on armcpu, now partitions an ATA card
from its own slip, makes its TATAStore inside a TMuxStore, formats it and
mounts it as the store "Card"; an entry written there reads back after a
restart, when the package mounts the card again by itself (f9127b11;
ctests `host.NewtonATASupport.store`/`.storerestart`).  It took a TStore
proxy over the ARM store (`ARMStore.cpp`), calls through the *private*
jump table (code built against one ROM calls slots directly; answered by
name, `PrivateJumpTable.cpp` generated by `gluetable.py --private-for`),
and translators for event bodies holding pointers (the driver's store
events).  A host fault found on the way (f3881b2c): `IdleStrokes`' guard
was a host global where the ROM keeps it in the stroke world (+0x38),
cleared by SaveRecognitionState - so a modal dialog opened by a *tap*,
as ATA Support's are, could never take taps of its own.  Left: removing
and reinserting the card (the driver reboots the machine when a mounted
store's card is pulled, which the host only logs).

## 2026-10-01: the windowed Welcome that would not go on

The owner's windowed newton stayed on Welcome after Continue.  Bisected
to 70040d5c (the ROM's screen task); the cause was older, a kernel bug it
exposed (dbef4417): a message's kTimeOutImmediate (-1) reached
`SMemMsgSetTimerParmsKernelGlue` sign-extended into a pointer-sized ULong,
no longer matched "no timeout", and waited 2^32 ticks (19 minutes) - so
the screen task's `SleepTill` never came back after the first update.
The newt world's own drawing still showed (each StopDrawing blits it),
but the inker draws the calibration screen outside those brackets, and
it never reached the window: calibration ran invisibly.  The timeout is
now narrowed to 32 bits (DEVIATION), for every immediate send and
receive.  Headless tests read the screen's bits, not the window, so none
saw it; `newton --window-pen` now hands a script's taps to the window as
mouse clicks and checks the display the window paints (ctest
`host.NewtonWindowPen`; `--limit N` ends a windowed run).  Before that,
an old newton.exe booting a new object file (a relink that failed while
the program ran) had looked like the same fault.

## 2026-10-01: encrypted printing, with the owner's trust policy

ipps:// goes over the host's own TLS - Schannel on Windows, OpenSSL
elsewhere - (abf291bc).  A certificate the system does not vouch for
(a printer's self-signed one, the usual case) is checked against the one
pinned for that printer: unknown, the Newton asks whether to trust it,
showing its fingerprint; changed, it warns with both fingerprints; either
way the user may trust it (pinned on the store) or cancel the job.  The
slip is put up from the print task as the ROM's print problem slip is, so
nothing deadlocks.  A cancel shows no alert, as the ROM treats any user
cancel.  Six pen-driven ctests over committed test-only certificates.
The ';'-split ctest regexes are fixed (d99815f1): `host.NewtonPower` and
`host.NewtonPrintAddPrinter.remove` had been passing on a prefix of their
output.

## 2026-10-01: displays of any size; lexicons and character tables as text

- `newton --display WxH` fills the window (the owner's request).  The
  320x480 came from the ROM itself: `GetAllRawDisplayParams` answers a
  built-in table unless a global `AllRawDisplayParams` exists - the hook
  a machine with another screen fills in - and the host now defines it
  for any other size (DEVIATION); a window wider than tall starts in
  landscape; the host panel's raw readings scale so the pen reaches the
  whole display (past pixel 511 it could not).  The splash, Setup, the
  Notepad, Dates, the button bar and the Extras drawer fill the space;
  Names, the Calculator, slips and dialogs keep the sizes their own
  templates give them.  ctest `host.NewtonBigScreen` at 1024x768.
- The 40 lexicons are editable text (`.words` word lists, `.lex` graphs of
  character sets; `tools/lexicons/newtonlex.py`) and the 16 Unicode,
  sorting and break tables too (`texttable(...)`,
  `tools/tables/newtontables.py`), all built back to the ROM's bytes, an
  edit relaid out where it outgrows its room.
- `coverage.py --categories`: 87.3% of the ROM code's bytes are cited;
  `docs/next-steps.md` says what the rest is.

## 2026-10-01: printer problems reported the ROM's way; printers removed

A job an IPP printer refuses, or that cannot reach it, ends as the
driver's kPR_ERR code and the ROM's own Print alert ("No printer is
connected.", "Printer problem.", busy, "Lost contact with the printer.");
and the printer's state, asked by IPP where the ROM's TPSPAPDriver asks
PAP (at each page boundary and every eighth write), becomes the ROM's
print problem slip - no paper, a jam, a door open, no ink, off-line -
until the printer is well, when the job goes on (1f7b498d).  The Network
Printers panel removes a printer, from its own list, the Print slip and
the recent printers, the current one falling back as the ROM's default
configuration (@285) has it.  Found: CMake splits a PASS_REGULAR_EXPRESSION
containing ';' into alternatives, any one passing - so such a test can
pass a hung run.

## 2026-10-01: the PSS manager's slots as ATA Support sees them

`ARMMapDevice` makes ARM addresses whose every access the host answers;
`ARMPSSManager.cpp` uses it to present `gPSSManager` and the slot table
in the ROM's layout - only the fields ATA Support reads - and to turn its
writes (the slot count, a slot's state, a store info with its ARM store)
into calls on the host's own PSS manager, the store becoming a host proxy
over the ARM instance; anything else is refused and traced (DEVIATION).
With a blank card the driver marks slot 0 mounted with no store yet; it
mounts its stores itself from NewtonScript, which wants the TStore proxy
next.

## 2026-10-01: protocol parts on the ARM interpreter, layer 3: the ATA drive read

ATA Support's services run on armcpu: socket interrupts (the ARM
interrupt proc called through a host thunk), card power, delay timers,
`printf` - TimedOut and the short delays being interrupt safe points,
since an ARM driver busy-waits there for the card's interrupt (DEVIATION).
The host's ATA model raises INTRQ as a CompactFlash card does and has the
CF configuration registers in attribute memory, which ATA Support resets
the card through.  The driver identifies the drive and reads its
partition map.  `gluetable.py --whole --unanswered` lists what a
package's code will stop on.  Found: the driver's store side mounts its
stores by writing straight into the ROM's PSS manager's slot table
through the global `gPSSManager`, at an address picked by ROM version -
the host will present that layout and turn the writes into its own PSS
manager's calls.

## 2026-10-01: beams received automatically

With the In/Out Box's auto-receive on, the IR sniffer ('snif',
`comms/SniffIRTool.h`: TSniffIRTool, IRSniffService) holds the port
passively and listens for the start of an IrDA or Sharp IR beam; on one
it lets go and tells the newt world, whose `IRConnectRequest` starts the
Beam transport's receive (b887acfe).  ROM bug kept: setting the 'irsn
option copies the tool's setting into the option instead.  ctest
`host.NewtonBeamAutoReceive`: one newton beams, the other, untouched,
receives the note.  365 tests.

## 2026-10-01: protocol parts on the ARM interpreter, layer 2: an ATA card recognised

armcpu now runs the kernel side of a package's protocol parts
(f188bda6, `ARMKernelGlue.cpp`): an event handler whose methods are ARM
code, async messages, port sends sync and async, semaphores, times and
timers; `ARMLists.cpp` the list classes over ARM memory (the ROM's own
cannot run on a ROM-free boot); relocated code binaries kept at a fixed
address, since their objects outlive a call.  ATA Support's own
TATASimple replaces the ROM's, and its TATACardHandler recognises an ATA
card, reads its partition info and installs its services (ctest
`host.NewtonATASupport.card`).  Next: the socket interrupt, the ATA card
server's messages, and the store.

## 2026-10-01: printers on the network, found and kept

Both ways the owner asked for (78f87647): the ROM's own "Choose Network
LaserWriter" answered from a host DNS-SD browse (one zone, "Local
network"), `TPSPAPDriver` registered with its PAP calls replaced by IPP
(DEVIATION); and a host Network Printers panel in the Prefs adding IPP
printers in PostScript or HP PCL, each frame carrying its service name
and URI and kept in the panel's System soup entry.  Found on the way:
the ROM's `networkChooserDone` never flushes the user configuration, so a
chosen network printer did not survive a restart - the host's `NBPStop`
now flushes it (a host addition, for the owner's "persist across
restarts"); HP printers spell their PCL type 'vnd.hp-PCL'; an added
printer is found again by name at each job, since its port need not
last.  The real browse found the owner's HP Color LaserJet Pro M479.
362 tests.

## 2026-10-01: package backup by id; what lives across a warm restart

- Executing packages in place (XIP) is not reached: `StorePackage` picks
  the XIP store only for a package flagged 0x08000000, which no fixture
  carries, and moving a package to a card copies it with the allocator it
  already has - not built (`docs/packages/README.md`).
- `BackupPackage(CPipe*, packageId)` (0x16093c), exported for packages'
  native code, writes a stored package out by its id (8d9971cd).
- `os600/user/UserPersistent.h` (b81f7c80): the tablet calibration kept
  across a warm restart, the patch info calls, `InternalRAMInfo` - so
  Gestalt's system info carries the RAM size, which was 0; TStore's
  protocol glue cited.  349 tests; 12596 of 16671 functions (75.56%).

## 2026-10-01: protocol parts on the ARM interpreter, layer 1

A package's protocol part with no host stand-in now loads and runs on
armcpu: `ARMWorld.h`'s lasting ARM world (host memory regions, card-bus
regions reaching the host's ATA model, host traps, glue registered from
outside, `ARMCall` on each task's own world), `ARMProtocols.h`'s loader
(the part copied, relocated, its class info read and a host stand-in
registered), proxies per interface calling the ARM dispatch table, and
mirrors standing for host objects (the name server; `ARMCardHandler.h`'s
TCardHandler proxy with mirrors of the card socket and card).  ctest
`armcpu.ARMProtocols`.  ATA Support's four driver parts load; its
InstallScript now stops at TAEventHandler's constructor - the kernel glue
(event handlers, async messages, ports, semaphores, lists, timers) is
layer 2.

## 2026-10-01: Kallisys ATA Support installs

The owner's ATA Support 1.0 (Kallisys) installs on the host (bade406f):
its installer's native code runs on armcpu - the machine check, the
dialogs, and DecompressPackage (3.7 million ARM instructions) - and
stores the driver package "ATA Support:Kallisys" on the internal store,
where it survives a restart (ctests `host.NewtonATASupport`/`.restart`).
armcpu gained the glue it needed: `TUGestalt` answered in the ROM's
layout, `NSSend` with 0, 2 and 4 arguments, `MemError`, `TUObject`'s
destructor.  `NEWTON_SAVE_PACKAGE=<file>` writes a package stored from a
binary to a file.  The driver carries four ARM protocol parts
(PATACardServer, TATAStore, TATASimple, TATACardHandler) that are reported,
not run; running them - host proxies for protocol interfaces, the ARM's
kernel calls, then the store mounted - is next, in layers.

## 2026-10-01: fonts, the screen task, external events; two sweep findings that are the ROM's

- The sweep's two errors are the ROM's own: the World Clock's city form
  throws on every close and `TView::Delete` swallows it (a curiosity), and
  a Calls slip's half-second procrastinated check fires after the slip
  has closed.
- `StrFontWidth` measures a rich string's ink words at their own width.
- `OpenFont` keeps the ROM's four-entry font cache, falls back to the
  system font for a family that cannot open, and substitutes PostScript
  fonts on a printer's port; scaled sizes already worked (a stale note).
- The soups' notes were mostly stale; `MakeEntryAlias` honours
  `gNeedsInternalSignatures`.  `ScreenPixel` does answer 0 for black (the
  fax viewer is gray-shrunk).
- 'xnwt events and `SendRunScriptEvent` (`newt/ExternalNewtEvents.h`).
- The ROM's screen task: three semaphores, the 'scrn update task blitting
  at most every 33 ms once no bracket is open and no alert holds the
  LCD - an alert now really blocks it.
- 341 tests; 12487 of 16671 functions (74.90%).

## 2026-10-01: ATA cards as far as the ROM goes

An ATA (PC Card / CompactFlash) card is driven by the ROM's own
`TATASimple` (task-file programmed I/O, identify, LBA and CHS reads and
writes, reset, power) and read by `TCardATALoader`, which takes the
card's Apple partition map (or one inside an MBR) and loads the packages
of its driver partitions (92348280).  The ROM has no ATA handler or store:
those come from a driver package.  Host: a CompactFlash model behind the
card's register window (`hal/host/HostATA.cpp`; `hal/CardBus.h` keeping
the ARM's rotating unaligned load, which the ROM relies on for the data
port), `tools/cards/atacard.py`; ctests `pcmcia.ATACard`,
`host.NewtonATACard`.  A ROM quirk kept: after one failed command the
drive's error bit stays set and every command fails until a reset.
DEVIATION: the ROM jumps into a card's Apple_Newton boot code, which the
host cannot run.  `host.NewtonCardAlert` could not be made to fail again
under heavy load; its card file moved into the build directory and it
now says which wait failed (573e082d).

## 2026-10-01: printing in PostScript and HP PCL, to a network printer by IPP

The owner chose the ROM's PostScript and HP PCL drivers, printing by IPP
(62575a81): `TPSPrinter` whole (67 functions, its 12 port procs, the
`TPSPrinterDriver` seam; DSC PostScript with the ROM's prolog, Mac-encoded
fonts, shapes, patterns, text, ink words, bitmaps) and `ThpPCL` (PCL 5
raster, PackBits), both registered as the ROM registers them; a host comm
service `'ippc` sends the job as an IPP 1.1 Print-Job over the host's
sockets.  `newton --ipp-printer URI` offers the two IPP printers under
Choose Other Printer; `tools/print/ippprinter.py` is a fake printer and
`jobcheck.py` checks a job; a Notepad note goes through the Print slip to
it in each format.  ROM bugs kept: `FixedToString` drops the minus sign,
`Draw1Path` fills with the misspelt `PatternFIll`, `PrStdCurve`'s `SLW`
without a saved width, `CountBitsInPattern` recounting a row's first
pixel, `FlushBuffer`'s shrinking extra and repeated character at a cut,
`PrStdBits`' ignored top and unmatched gsave, `SendPSBinary`'s resent size,
`TPSPrinter::Delete`'s leaked font handle.

## 2026-10-01: the fax test checks the page on the screen

`host.NewtonFaxReceive` passed while its snapshot showed the Welcome
screen: a fax arriving before Setup's Welcome was up had Welcome open on
top of the In Box, and the test only read log lines.  The demo now
listens once Welcome is up and counts the page's dark pixels before its
snapshot; the Class 2 test writes its own snapshots.

## 2026-10-01: the Notepad's last paragraph and page pieces; small leftovers

- A paragraph's selection is drawn as the ROM draws it (offscreen bits
  XORed by its PostDraw, or by the page when the page is the hiliter);
  a latent host fault went with it - the paragraph's non-virtual
  DrawHilites hid TView's, so the page's DrawHiliting never reached it.
  A paragraph that grows pushes the paragraphs it now covers down, as an
  undoable move (`TEditView::ChildBoundsChanged`, ctest
  `host.NewtonPushDown`); `UpdateCachedBounds`/`SimpleOffset`,
  `TEditView::PointToCaret` and `SetValue` (ROM bug kept: 'textFlags never
  reaches the context).
- NSOF's writer finds precedents in the ROM's PATRICIA trie
  (`TPrecedentsForWriting`); `TRecognitionManager::Update` a method;
  `TStrokeUnit::SizeInBytes`, the word recogniser's start and end times,
  the domain's constructor and destructor; `TKeyboardView`'s destructor
  gives back the legends' pattern the host had leaked.
- 332 tests; 12354 of 16671 functions (74.10%).

## 2026-10-01: writing over a letter; the views' NOT YETs 28 to 6

- A letter written over a letter of a word is read again as one letter
  (172b0e91): `ReclassifyCharacter`/`MakeCharArea`, the controller's
  `ClassifyInArea`, the word unit's interpretation copies (two ROM quirks
  kept).  ctest `host.NewtonOverwrite`: an o over the n of "ton" gives
  "too" (a curiosity: alone, the o is read as a zero).
- Views (51a974d7): the drag-shadow frame's grip picture at the top of
  every slip that has one; a gauge's limits solid gray on a deeper port;
  `TPictureView`'s hilite and drag; `RemoveAllViews`, `UnregisterKeyboard`,
  `CaretValid`, `MoveBehind` as the ROM's.  The views' NOT YET markers
  from 28 to 6.  331 of 331.

## 2026-10-01: the keyboard connected at the first key; more of the page's editing

Remote writing on by default is the ROM's (its default userConfiguration),
and so is the caret on a fresh note - but only with a keyboard connected
(the Notepad's editor template positions it when `KeyboardConnected()`).
The windowed newton told the system a keyboard was connected at start,
which made every session look like a MessagePad with a keyboard; now the
first key connects it, as the ROM's DoKeyEvent does (2eb60030).  Also:
the paragraph's destructor lets its correction info go, deleting a
selection brackets the corrector (`SetCorrectorBusy`), `FlushWordAtCaret`
offers the word at the caret to the auto-add list, and the paragraph's and
the page's `GetValue` are the ROM's.

## 2026-10-01: where a written word goes on a page

`AddNewParagraph`'s placement decoded (567beb06) with a new tool,
`analysis/framewalk.py`, which follows a function's stack slots as frame
offsets - capstone lists `ldr rX,[sp],#-4` as `pop`, raising sp where
the instruction lowers it, which is why an earlier trace did not balance.
An ink word is measured as text (TextBounds through its ink font) and
lined up with the page; the host's own "from the middle of the box"
placement is gone.  With remote writing on and the caret on the page,
the word goes at the caret (ctest `host.NewtonRemoteWrite`).  Remote
writing is the default and the Notepad keeps a caret on its first line
after Setup, so every pen demo's written word now lands on that line.

## 2026-10-01: the caret gestures the ROM's way; views NOT YETs 46 to 28

- The caret gestures insert as the ROM's do (e6b33c04):
  `InsertHorizontalSpace` through `DoInsertItems` (a space measured with a
  one-character text object), `InsertVerticalSpace` through `AddWord`,
  `CheckAndDoJoin` removing through `DoInsertItems`; and the insert areas
  (`views/ParagraphInsertAreas.cpp`): a caret with a tail leaves an area
  whose leftover white space the paragraph's idler takes out, each block
  undoable, once the pen has rested 90 ticks.  ROM bug kept: a deletion
  swallowing a whole area leaves its length negative.  ctest
  `host.NewtonCaretSpace` ("ton to" joined, split, a gap opened and
  written into: "ton to to").
- Views (6dadcb2b): `TView::Printing`, the page's caret on the selection
  stack (after a scrub it goes back where it was), `AddNewParagraph`'s
  `SaveAddedUnitBounds`/`AddWordInfo` - so the corrector for a word just
  written offers the engine's readings and the ink, not the spelling list.
- The two year-2010 tests write separate snapshots (461f5228).

## 2026-10-01: a paragraph's text read back the ROM's way

The rest of the paragraph's line work (37b0c4a3): what is asked of the
laid-out lines goes through the ROM's code - `OffsetToBounds` over the
text objects, `PointToOffset`/`PointToWord`/`PointToWordBoundary` with the
callers' ROM margins, `PointToCaret` whole, `Area` for the selection,
`ScrubCharacter`/`ReplaceCharacter`, the arrows, the baselines at
+0xa0-+0xa6 - and the host's two shims are gone; `GetInterLineSpacing`
with several style runs; `TParagraphView::TextFlags` (0x38abc8).  (A "ROM bug" first
reported here - writing over a letter taking a box's top from its left -
was a misreading: an `ldr` from an odd stack offset without `asr #16` is a
packed 32-bit subtract keeping the low half; the ROM widens the box by
half its height, as the host had it.)  Screens: the corrector opens 5 px lower (a word's box
now reaches its descent), and a tap below a note ending in a return puts
the caret at the empty line's start.  328 of 328.

## 2026-10-01: a card's own package

A package kept in a card's attribute memory (Apple's CIS tuple 0x8e) loads
when the card goes in and comes out with it (89aa41a4): `TCardPipe` (ROM
0x4fefc-0x502f8) reads it as a stream, a card fault becoming a pipe
exception, and `LoadCardPackage` takes that path.  `tools/cards/
streamedpkg.py` makes such a package (a streamed frames part must be one
NSOF object) and `linearcard.py make --attr-package` puts it on a card;
ctest `host.NewtonCardPackage`.  A ROM bug found and kept: InstallFormPart
reads `deviceNumber` as a free variable where `a1.deviceNumber` was meant,
so every 'form part from a card fails with -48807 ("An error occurred
activating the package"); only 'auto parts and the other kinds come off a
card whole.  The owner added Kallisys's ATA Support package; its source,
having no licence, is not used - its own ARM code runs through armcpu.

## 2026-10-01: the ROM's own line layout for paragraphs

A paragraph's lines are now laid out by the ROM's `LineLoop`, transcribed
whole from the assembly (6ba221f8, `views/ParagraphLines.h`), over text
objects that read their characters through the ROM's text scanner
(a933b7a4); LineInfo, the caches, RealDraw with its ellipsis, SetBounds
and OffsetToCaret are the ROM's.  Two ROM quirks kept; one DEVIATION (the
style runs ending early, where the ROM reads leftover registers).  Every
screen difference against two baseline runs (`tools/imaging/pgmdiff.py`)
is accounted for: a selection no longer reaches below a line's descent,
ink words sit at their line metrics, centred text moved a pixel, the caret
in an empty line is at `LeftEdgeOfEmptyLine`.  The PalmDoc page that drew
one line draws all seven.  Hit-testing, the selection and scrubbing still
measure through two host shims - the next step.  325 of 325.

## 2026-10-01: every fixture package used for what it is for

RoutBook (rtbk) makes a book's Action button alternate between the
book's own routing and a text target; ctest `host.NewtonAppRoutBook`
(`twonewtons.py`) beams Newt's Cape's help book page as text from one
newton to the other, whose In Box item holds the page's text.  With it
every package in `fixtures/packages/` has a test that uses it as a user
would.  A build directory outside the main tree points at the shared ROM
build with `-DNEWTON_ROM_BUILD=` relative to `src/../build/`.

## 2026-10-01: the card alert test waits on conditions

`host.NewtonCardAlert` failed in every full parallel run: `card-alert.ns`
waited fixed times (2-5 s) and checked the alert before it was drawn.  It
now waits for the card's store to mount (answering the Erase dialogs),
for the alert's pixels, and for the alert to come down and the store to
be found again; 12 of 12 beside 16 hogs, 4 s instead of 17.

## 2026-10-01: the rest of Newt's Cape's companions, and its trial

`host.NewtonAppNewtsCapeHelpers` now also reads a Latin-1 page through
the ISO-8859-1 encoding, has a downloaded MOD tune made a package of its
own and installed (mdsv and NewtPack; playing it wants ModPlayer, not in
the fixtures), opens Newt's Cape's help book, shows Pkg Info, and follows
the trial's expiry with the clock set forward (asked to register at 31
days, expired at 46; Register... is disabled in this release) (022c8632).
The package's own bug kept: mdsv titles a notice with a symbol, on which
the ROM's IsSimilarItem throws when the next notice arrives.  (A book's
Action button that seemed out of reach was a tap in the wrong place: the
book is laid out as Copperfield's BuildDisplayParams lays out a 240-wide
page, and its Action button works.)

## 2026-10-01: the host-order classes swept; Newt's Cape's audio and PalmDoc helpers

- Every SetClass/ObjClass and class-carrying AllocateBinary in `src/` and
  every SetClass in `romsrc/` checked for text, reals or shapes under a
  class HostOrder did not know: MakeWedge's 'wedge and GetPolygons'
  'polygon added; armcpu's SetClass glue goes through FSetClass (49907ed3).
- ctest `host.NewtonAppNewtsCapeHelpers`: a WAV downloaded through Newt's
  Cape goes into the In Box as audio (its viewer is another package, not
  in the fixtures), and a PalmDoc e-text becomes a page.  Found: that
  page's paragraph draws only its first line, ellipsised - handed to the
  line-layout work.

## 2026-10-01: the Extras drawer's labels

The owner found every Extras icon label drawn as boxes.  The drawer makes
each label with `MakeTextLines` and then turns each line's data back into
a 'string (`GetIconShapeText`); `MakeText` gives its copy of the string the
class 'textData, which the host did not count as text in its own order,
so since 2ae2efb8 the script's `SetClass` swapped it as a change of kind.
'textData and 'TextBox are now host-order UniChars (3bdaa273,
test_Strings).  The byte-order audit had covered the paths bytes cross,
not the classes a C++ native gives a copy of a string.

## 2026-10-01: tracing, breakpoints, and three stale items

- Tracing and breakpoints (2c751f57): all the Trace* functions
  (0x35e4f4-0x35f030) over `vars.trace`, `HandleBreakPoints`, and
  `SetBreakPoints`/`EnableBreakPoints` answering the previous value, the
  latter resetting the fast loop; ctest `host.NewtonScriptTrace`.
- `LineInfo`'s +0x18 is the bottom below the baseline, not the whole line
  height, so `InsertHorizontalSpace` no longer counts the ascent twice;
  `GetRangeProperties` makes 'offset the ROM's way (nought under the host's
  line layout); `ComputeParagraphHeight` was right (9a44cb5d).
- Stale: the Assistant's "tomorrow" (it schedules for tomorrow;
  `host.NewtonAssistTasks` now checks, cfc27648), RegisterGestalt and
  ReplaceGestalt (already in), NTKStackTrace (already in).

## 2026-10-01: FastRun1; the host's idle cost

- `FastRun1` (0x2ee138) and its helpers (5cfa447f): the ROM's fast
  bytecode loop, for ROM and package code only; bytecode about twice as
  fast.  Kept for fidelity as well as speed: a ROM native called from ROM
  code runs in its caller's VM state, and setAref on a read-only frame
  throws the read-only error.  DEVIATION: the stack top is written back
  before inline calls that may allocate, where the ROM risks a collection
  freeing a value still on the stack.
- The host runtime woke every parked task thread (about 90) at each baton
  handover, some 400 a second at idle; each thread now waits on its own
  condition (5e98cfe2).  Idle newton 10-13% of a core to about 1%;
  drawbench 17-19 s of processor to 0.6 s.  The pollers only looked hot
  because of it.  Under the faster host, `walkSetup` met a tap on
  Welcome made before startup had finished; it taps again now.
  319 of 319, and the suite under load.

## 2026-10-01: the modem tests' fixed ports

`host.NewtonModemAnswer` failed once in a full suite: it and
`host.NewtonModemDial` named fixed echo ports (52376, 52375) in the
ephemeral range, which another test's free port could already hold.
newton now says which port `--tcp-echo 0` took, and `fakemodem.py
--incoming echo`/`--number N=echo` use it; `stress.py` runs such copies
at once, 8 of 8 beside 8 hogs.

## 2026-10-01: string VBOs big-endian; an older host's stores repaired

A large binary of a string class, and the text engine's 'text, are now
big-endian on the store and host order while mapped (671bd71f).  Found on
the way: the LZ decompressor writes up to 3 bytes past its count, which
overran a mapped block made exactly its own size and damaged the C heap
(a 646-byte Newt's Cape page); mapped blocks are whole 0x400-byte pages
now.  A sparse store file now marks itself as holding binaries in a
MessagePad's order (header word 0x28 bit 0), so one an older host wrote
is recognised and repaired once on mount (`RepairHostByteOrder`,
DEVIATION): what it holds that is affected is the System soup's volume
reals and the text NetHopper, Newt's Cape and Works keep, each turned only
where it reads implausibly.  A flat (`--flat-flash`) file cannot carry
the mark and is taken to be a MessagePad's.

## 2026-10-01: the binaries the host keeps in its own order, audited

After the string bytes Newt's Cape showed swapped, every path where a
host-order binary (a string of any class, a real, a shape's halfwords)
meets a MessagePad's bytes was checked (2ae2efb8, dcdffc53): NSOF and
store objects wrote reals (and NSOF string subclasses) little-endian;
the importer knew strings only by name and missed the inheritance
frame's ('phone, 'name, 'address ...); script `SetClass` between a string
and a binary, armcpu's windows onto strings and reals, an endpoint's
'binary form and the Connection's WriteBytes/ReadBytes saw host order.
All fixed over `frames/HostOrder.h` and `frames/BinaryBytes.h`.  Stores
the host wrote before this read their reals swapped.  A large binary of
a string class (a Works document's text) is still kept in host order.

## 2026-10-01: the performance paths, first measurements

On an optimised build, by the task thread's own processor time
(`HostThreadCPUTime`, 507c877c; benchmarks `demo/scriptbench.ns`,
`inkbench.ns`, `drawbench.ns`):
- `GetProtoVariable` uses the proto caches as the ROM does (14cda847):
  the walkthrough's Names/Dates step 297-328 ms to 235-250 ms.
- InkFont's fast path, `DrawBufferedPoints`/`InkerLine` (fbcb41ad): 3000
  redraws of a paragraph of ink words 187-203 ms to 109-141 ms, and a
  few pixels per ink word now match the ROM's inker line.
- The font cache is left NOT YET: 19,110 OpenFont calls over drawbench
  take 5 ms in all, and nothing the ROM shows depends on it.
- Found: most of the host's processor time is not the Newton's.  Over
  drawbench the process used about 18 s and the newt task about 1 s;
  idle after Setup it uses 13% of a core, in the baton handoffs and the
  interrupt, socket and IR pollers.

## 2026-10-01: the fixture applications used for what they are for

Nine ctests (`host.NewtonApp*`, `demo/apps-*.ns` over
`demo/apphelpers.ns`) use RPNcalc, Daleks, Mahjongg, NewtHack, Note2Net,
the Fonts package, NetSched and Newt's Cape's companions (HTMList, a
package downloaded and installed) through their main functions, checking
the results on screen or in their soups.  One host fault found: a
string's raw bytes were in host order where the Newton's are big-endian,
so a built-in copying bytes between a string and a binary swapped them
(Newt's Cape's install question showed boxes for "Monaco");
`frames/StringBytes.h`'s `TStringBytesAsROM` presents them big-endian to
BinaryMunger, the Extract*/Stuff* family and ExtractBytes (DEVIATION).
The applications' own bugs seen, kept: RPNcalc shows -0 for every
negative trig answer (`value < 1e-14` for `Abs(value) < 1e-14`), and
Note2Net's hand-typed URL throws on `StringToNumber("")`.  319 of 319.

## 2026-10-01: demo ctests; notyet.py outside comms

- Ten demos made ctests (837a5756, fbbace76): drag (it fails on the old
  paced pen, so that is guarded now), write, scrub, correct, shapes,
  snapping, modal, assist, open-apps, assist-tasks, their pen helpers
  gathered into `demo/penhelpers.ns`; open-apps and assist-tasks never
  quit and had globals named index and next, both fixed.
- `RemovePackage` deallocates a package kept on a store and sets the
  card reinsert reason while its parts come out (4eb11385).
- `TNewtWorld::MainConstructor`'s tail as the ROM's, `AllocateEarlyStuff`
  making the locale's sortId the default sorting table; `RotBitmap180`
  flushing a large binary's bits (367197b1).
- `TGrayShrink`, the fax viewer's zoomed-out gray (dd87bfa9; two ROM bugs
  kept).
- `InkOff` stops the inker mid-stroke; `HobbleTablet` never sent
  anything before, its port being unset (e41bcee2).
- Left NOT YET: performance paths (proto caches, FastRun1, the font
  cache, InkFont's fast path), what no user path reaches, and hardware.
  311 of 311.

## 2026-10-01: the application sweep

Six sweeps on a fresh store, each opening about 35 applications (every
Extras-drawer app and the root's other application templates, every
fixture package installed) and giving each 40 random taps, scribbles,
words and keys with the missing-native and exception traces on
(`demo/sweep.ns`, `tools/host/sweeprank.py`): no unbound native, no NOT
YET line and no unanswered armcpu call.  One host limit fixed: newton
queued at most 31 packages and lost the rest with only a stderr line
(now 255).  What remains is in `docs/next-steps.md` ("The application
sweep"): the NIE's ARM link modules (Ethernet, LocalTalk, PPP/SLIP)
have no host stand-in, the Host network link standing in for them; and
faults in the applications themselves that a MessagePad would hit too
(Daleks tapped before its set-up, NetSched with no URLs, a Calls delayed
action on a closed view, Newt's Cape 2.0 refused over 1.6).  Random use
shows what errors, not what is wrong; scripted use of each application's
main functions is next.

## 2026-10-01: ink dropped on a paragraph, ink words joined, a paced pen that was not

- A host bug (47ad2077): a paced pen's records went into the tablet
  buffer all at once, because feeding each with `InsertTabletSample`
  woke the inker, whose next idle fed the next straight away - so every
  pen drag saw the pen already up (`demo/drag.ns` has no ctest, so
  nothing caught it).  The hook now feeds them with
  `TBCInsertTabletSample`, one per 50 ms inker idle.
- Ink dropped on a paragraph becomes an ink word at the view's x-height,
  character 0xf701 (`TParagraphView::Drop` 0x17fc20 over `InkConvert`;
  ab5106f4, ctest `host.NewtonDropInk` with the pen).  A press within 60
  ticks of the previous click is a tap-drag's second half
  (`PartOfTapDrag`).
- Joining two ink words with the caret gesture was already there; ctest
  `host.NewtonJoinInk` now does it with the pen (40a2c6a9).
- The keyboard gestalt 0x0200000b sets `gKeyboardConnected` (754794de);
  nothing on the MP2x00 answers it.  `FixupDropData` was already in
  `text/TXView.cpp`.
- The math views (classes 84-86, 20 functions) are left NOT YET: only
  the 'MathForm stationery would make one, nothing in the ROM, its
  extension or the fixtures makes that, and the math recogniser is not in
  the U.S. ROM.

## 2026-10-01: rereading selected ink; the container view's recogniser and editing

- A double tap on a page's selection of ink reads it again (96c366cf):
  `TEditView::RealDoCommand`'s double-tap arm, paragraphs' ink words by
  command 0x1a, shapes of ink sorted into reading order by `SortTextInk`
  and its line sort (`views/SortInk.cpp`) and read by 0x19.  ctest
  `host.NewtonRereadInk` does it with the pen: "on" written before "to",
  lassoed and double tapped, reads "to on".  A tap within half a second
  of the pen coming up after writing is taken as more writing
  (`HandleUnit`'s fPrevUpTime + 30), so pen demos wait on Ticks().
- `TContainerView`'s recogniser and editing methods (c1bafda0): scrubs,
  carets, lines, words and taps handed to the children (ROM quirk kept:
  a whole scrub only asks them), `PointOverText` a TDataView virtual at
  +0x138, `AddHilited`/`DeleteHilited`, aeAddData/aeRemoveData with undo,
  `ChildBoundsChanged` keeping a 5-pixel gap,
  `TView::TransferCopyProtection`.

## 2026-10-01: the docking loader

A device plugged into the serial port hands the Newton the package that
drives it, and the Newton stores and installs it (`comms/SCPLoader.h`,
the 'scpl task, ROM 0x1b9d08-0x1baaf8; the connection-protocol tuples
`comms/CPMessages.h`; the newt world's `HandleSCPEvent` and
`HandleInterConnect`).  `tools/dock/scpdevice.py` is the device; ctest
`host.NewtonSCPLoad` installs monaco.pkg through it.  A host bug found:
`CMGetServiceVersion`'s not-found error was -26030 where the ROM's is
-26002, which would have made every device look already served.  ROM
bugs kept: the message buffer allocated afresh on every load and never
freed, `ReadTuple` reading whatever length a tuple claims, and a failed
load left in flight so every later load answers busy.  The interconnect
pin's handler (TICHandler) is hardware and stays NOT YET;
`HostInterconnect(state)` sends the event it would.

## 2026-10-01: notyet.py's views and stores markers

- Stores (81d49b64): `EntrySize` counts an entry's large binaries;
  `FillChunkArray` and `LODefaultBackup` report progress to their
  `TLOCallback` (the part fields the ROM leaves as stack rubbish are
  nought here).
- ViewAutopsy's slow motion: offscreen bits drawn on the screen, view
  effects left out (0c702ffe).
- `AddDelayedAction` re-arms the newt world's idle timer as the ROM's
  does (7556e88f).
- Views (e3672e07): a paragraph hilite keeps a copy of its text (ROM
  quirk kept: `CopyFrom` does not copy the bounds); `SetValue` takes a
  rich string apart and an emptied paragraph is removed by its page;
  `GetStrokeBundleFromCommand` answers the unit's word info; a key event
  sets `gTickleTime`; `CheckForCaretRemoval`; strokes waiting to become
  ink are re-inked when an update meets them.  A batch of stale comments
  (690f252c).
- `tools/newton-rom/analysis/romdisasm.py` (1ce7a72d): a ROM range
  disassembled from rom.bin with capstone, for when Ghidra is locked.
- Still NOT YET, user-reachable: a double tap on selected ink words
  (`SortTextInk`, `MakeKidForSort`); also TContainerView's recogniser and
  editing methods, the math views, RAM stores and TFlashAMD.

## 2026-10-01: package card handlers, packages off an endpoint, the comm manager's services

- Package card handlers reach the card server (c389b84a):
  `TCardPartHandler::Install`/`Remove` (0x4ff30, 0x50044) call
  `AddCardHandler`/`RemoveCardHandler`.  A package's protocol part is ARM,
  so a registered host stand-in takes its place
  (`packages/ProtocolStandIns.h`, DEVIATION).  The only card handler in
  the fixtures is the NIE's `TLanternCardHandler`, re-expressed under the
  NIE rule (`thirdparty/nie/LanternCardHandler.cpp`, ctest
  `thirdparty.LanternCardHandler`; a part bug kept; its driver world NOT
  YET).  The "card server is NOT YET" lines at every boot are gone, and
  `host.NewtonCard` fails if they come back.
- A package streamed off an endpoint (ee97fcf0): `gEndpointPipeHooks`
  carry `TEndpointPipe::AddToAppWorld`/`RemoveFromAppWorld` to the
  package manager (DEVIATION, layering); `TPackageLoader(TEndpointPipe*)`
  and `LoadPackage(TEndpointPipe*, ...)`; `TestEndpointStreamed`.
- The comm manager registers the ROM's services as it starts
  (`RegisterROMProtcols` 0x6ccac over `CMAddROMServices`), so they exist
  with or without a serial port; protoBasicEndpoint goes through the
  modem navigator first as the ROM's does (2e47d758).
- `TEzEndpointPipe` makes Sharp IR, MNP modem and IrDA connections too
  (ecd3f7e7; two ROM bugs kept; AppleTalk ADSP NOT YET).

## 2026-10-01: old host stores' word hints repaired

A writable store's entries with no hint chunks under handler 0 - which
only the host before f2ba101e wrote - are rewritten when it is mounted
(`RepairWordHints` at the end of `RegisterTStore`, DEVIATION confined to
that condition; 3458c38a), printing "rewrote word hints for N entries"
once, so Find sees them again.  About 60 ms a mount for 2100 entries.
ctests `host.NewtonWordHintsOld`/`.Repair` over a store written through
`NEWTON_NO_WORD_HINTS`.

## 2026-10-01: the word hints and the text cache

Entries are written with their word hints as the ROM writes them
(f2ba101e): `TWordHintsHandler`/`TOldWordHintsHandler` (quadgram hashes
in 64-bit chunks, one per 32 characters), `GetWordsHints` for a words
cursor, and `NextHintChunk` setting every bit at the last chunk as the
ROM's does.  The oracle is the WorldData package's 753 entries, written
by Apple's tools: the host writes the same 759 chunks byte for byte
(ctest `host.NewtonWordHints`).  The text cache was
`gObjTextDecompressor` all along (0x0c105358, not the made-up
0x0c10244c), let go by `ReleasePermObjectTextCache`.  Found on the way:
the cursor's destructor leaked its key data.  Entries in a store the
host wrote before this carry no hints, which the ROM never writes, so a
words query misses them (`docs/stores/README.md`).

## 2026-10-01: the front key views, hiding under a modal dialog

- `GetFrontCommandKeyView` (0x26145c) and `GetView('viewFrontKey)`/
  `'viewFrontCommandKey` in the ROM's full order (bfdb4976,
  `TestFrontKeyViews`).
- `:Hide()` under a modal dialog takes the view off the list waiting to
  be shown (`RemoveModalSafeView`), and `:Show()`/`:Hide()` answer true
  as the ROM's do (7abb6d8c, `TestModalSafeShow`).
- `SetChildrenVertical` was already whole; only its comment, from a
  cut-off disassembly, said otherwise (ab7e293a).
- Find measured on the host over a flash store: a words or text query
  over 2000 note-sized entries takes about 15 ms, so the word hints are
  wanted for the store format's sake, not for speed.

## 2026-10-01: two test flakes

- `intl.Dates` (9e1489c8) failed one run in 60 - at every whole minute,
  not only at midnight - because `TimeInSeconds() !=
  TotalSeconds(Date(Time()))` holds only while the seconds are not
  nought.  Those checks now pin the clock (30 September 2026 14:05:17
  GMT) and expect a difference of 17; passed at 190 pinned times.
- `host.NewtonBeamIrDA` (ccdec403) failed about one copy in 60 under
  load: the receiver answered the IrLAP connection too late and the
  sender gave up by the ROM's own timers.  The demos now resend and
  listen again as a user would (no ROM constant changed); 150 of 150
  stress copies passed, about one in 15 needing a retry.

## 2026-10-01: sorting tables kept on a store

A store now carries the sorting tables its soups are ordered by, so it
sorts the same on another machine (e8f793ca, a503f4d5):
`StoreSaveSortTable` (0x352b2c) and `StoreRemoveSortTable` (0x352dac)
keep [id, users, object id] triples in the persistent frame's
`sortTables`, a table's bytes in a store object of its own (table 1, the
ROM's, by id alone); two unnamed ROM functions, here
`StoreLoadSortTables` (0x352fd8, from `MakeStoreObject`) and
`StoreForgetSortTables` (0x353184, from `RemoveTStore`), bring them back
at mount and let them go at unmount.  The old comments' 0x327e3c and
0x327fe8 were inside QuickDraw's paths code.  `test_Soups`
`TestSortTablesOnStore`.  The TXView styles' packed integers are the
ROM's own answer (`TXNewtTextRun::GetNSObject` 0x240104 makes a compact
font for a ROM family).

## 2026-10-01: notyet.py's small gaps closed

- A piece of a paragraph taken out with ink in it comes back as a rich
  string (`ExtractRichStringFromParaSlots` over `MakeRichString`,
  b2c8960c).
- A string is spoken with its ink stripped from a clone
  (`ConvertToSoundFrame` over `FStripInk`, 29e94c74).
- The caret is clipped to its paragraph's edit view
  (`GetCaretClipView` - the ROM's vtable +0x140 is
  `GetEnclosingEditView`, not `GetHiliteView` as a comment said;
  dda18352).
- `GetStylesOfRange`/`ChangeStylesOfRange` on a protoTXView go to the
  text engine (`gTXViewStylesHooks`, 241c625a; the styles come back as
  `GetRangeData`'s packed integers, not yet compared with the ROM's).
- The command-key key-up throw in `test_Views` was the test's own doing:
  it had removed `vars.international`, and the ROM throws the same
  (93f0d1fd).

## 2026-10-01: the busy box where the ROM asks for it; stale NOT YETs

- The busy box (924411f8): `BusyBoxSend` moved beside the inker's port so
  the views can reach it; the newt world's dispatch and idle ask for the
  box when an event runs over a second (0x36) and allow it again after
  (0x35), pen tracking holds it off (pickers, keyboard, gauges, the
  hiliter, button tracking, view effects), and drags and resizes call it
  off (0x37).  `host.NewtonLiveInk` checks an event over a second shows
  it by itself after about 51 ticks.
- `tools/newton-rom/analysis/notyet.py` (1f58853c) lists the NOT YET
  markers naming something `src/` already defines: 172 of 462 at first,
  149 of 445 after one batch of stale comments put right (ed1045d8).
- The key help, opened by holding the command key, dismisses an open
  popup first as the ROM's `DoKeyEvent` does (963fa235).
- Found and left: a package's card handler (ARM code) needs the armcpu
  path before `TCardPartHandler` can add it; loading a package over an
  endpoint and the TXView style natives need hooks across library
  layers; a command-key key-up sent to a plain view throws
  type.ref.frame in `test_Views`.

## 2026-10-01: the Setup walk's lost tap

`common.ns`'s walkSetup sometimes stopped at Welcome ("setup name page:
waited in vain").  The tap past Welcome starts the pen calibration, and
the host's automatic calibration taps were held a fixed 500 ms; with
the inker late, `GetRawPoint` saw fewer than the twenty pen-down polls
it wants, and the calibration waited out its time limit.  The taps now
lift once the inker has taken 24 samples (6638ed6f, 4dc1c9db); a 50 ms
hold, which stalled every time before, gets through all eleven Setup
pages.  Seen in passing, not chased: `intl.Dates` failed once in a run
that crossed midnight, and `host.NewtonBeamIrDA` passed 5 of 6 under
stress ("the note sent: waited in vain").

## 2026-09-30: Newt's Cape browses, with images

ctest `host.NewtonNewtsCape` (aa6c590e, c9667bc7): Newt's Cape 2.0 over
the built-in NIE opens a page, checks its heading, text, link and the
picture's ALT text, then runs View > Load with Images…, ticks All, picks
Load and checks the GIF drawn from the image cache.  The GIF had shown
only as ALT text because Newt's Cape loads images only when asked, and,
once asked, its native GIF decoder stopped on two glue calls armcpu did
not answer (`EQ`, ROM 0x0031c820, and `BlockMove`); with both answered
it decodes in 157k instructions.  Two of Newt's Cape's own quirks are
kept and written down in `docs/comms/README.md` ("The web browsers").
`stress.py` counts `--port 0`/`--tcp-echo 0` as free ports.  Seen but not
chased: `common.ns`'s walkSetup now and then loses the tap past Welcome
("setup name page: waited in vain").

## 2026-09-30: the user-reachable NOT YET sweep finished

Eleven items done: clicks and sounds, keyboard editing, selections,
the caret, dates as text, the boot splash, picker keys, ink in pickers
and printing ink; the busy box and live ink came with c7129677, and
`TCursor::EntryChanged` turned out to be reconstructed already (only a
stale comment said otherwise, as did the Cursors notes on words, text
and tagSpec queries - bdb25ce7, f73c48bc).

## 2026-09-30: the host runs on Linux as well as Windows

The whole reconstruction now builds and runs on Linux with the system
compiler, and `newton` shows the booted machine in a window there as it
does on Windows.  `ctest` passes all 233.  Windows was left as it was: every
change either only applies where `long` is wider than the ARM's word, or
is the same value spelt so that it cannot be read two ways.

- The window and the sound are one implementation per host behind the two
  headers that were in `host/win32/` and are now `host/HostWindow.h` and
  `host/HostAudio.h`: `host/x11/HostWindow.cpp` is X11 (a Wayland session
  reaches it through XWayland) and `host/alsa/HostAudio.cpp` is ALSA, and
  `src/host/CMakeLists.txt` picks them.  A key still reaches
  `HostKeyboard.cpp` as its Windows virtual key code whichever host it
  came from, so there is one map from a key to the Newton's (ADB) code and
  not two.  A host with neither runs headless and silent, as before.
  Tapping Continue on the Welcome screen through the window goes through
  the tablet to the view system and brings up "Enter your Name", and a key
  types into it.  NOT YET: a package dropped onto the window (XDND).

- What a 64-bit `long` changes, and the six places that relied on its
  being the ARM's 32-bit word, are `docs/host-lp64.md`: the sound's
  decibel constants, the ROM's `rand` (which is why Mahjongg dealt itself
  a tile index of -6), `TNSDebugAPI`'s frame base (an arithmetic shift in
  the ROM, 0x002d2688), the shape solver's coefficient rows, the sides
  block's size and a dictionary chain's "nowhere".  `Fixed` and `Fract`
  are now pinned to 32 bits on such a host (`sync_ddk_headers.py`), which
  is what makes qd's `ToFixed` wrap as the ARM's does.

- Three that are Linux's rather than the word's: includes spelt in the
  wrong case; a static `std::condition_variable` destroyed with task
  threads still parked on it, which hung every program that booted the OS
  *after* its checks had passed (`docs/host-runtime.md`); and the window
  reading the display's pixels through a pointer `ScreenSetup` had freed
  and allocated again - which Windows' allocator hid by handing the same
  block back.

- `compression.LZ` was failing on Linux, and both halves of why are now
  settled.  Its data came from the C library's `rand()` - a different
  sequence on each host, so it was not the same test on two machines - and
  it asked the coder for an exact length that the coder does not give for
  a last block that is not a whole 0x400 bytes.  A stored one of 1021 to
  1023 bytes comes back padded to 0x400 (`DecompressBlock` 0x000ffa60,
  `CMP r0,#0x400; SUBLS r3,r0,#4; MOVHI r3,#0x400`), and a coded one can
  come back a few bytes long because the decoder reads codewords until the
  input runs out and the padding bits of the last byte can make one more.
  Both are the ROM's, and the new ctest `compression.LZOracle` is what says
  so: it runs the ROM's own `TLZCompressor` and `TLZDecompressor` on the
  ARM interpreter over the ROM image (the jump table aliased at
  0x01A00000, host traps for the two allocators the compressor's `New`
  calls) and holds the reconstruction to the ROM's answer - the same
  compressed bytes, the same restored bytes and the same length - at every
  size from 0 to 0x900 and around the stored path's boundary.  All 2305
  agree, the 76 that do not round-trip exactly included; "fixing" the
  stored-block length makes it fail, which is what it is for.  The round
  trip now asks for the bytes back always and the length back whenever the
  source is a whole number of blocks, which is all the store compander
  ever hands it.  The full suite is 233 of 233 (five of those want
  `build/<ROM>/symbols.json`, so run `dump_symbols.py` on a fresh
  checkout).

- `tools/ntk/inspector.py` no longer skips the download half of
  `host.NewtonNTK`: the expression that tells the script to stop listening
  may have the link go down before its own result comes back, which it
  did on Linux every time and on Windows never.

## 2026-09-30: the ROM-free track, step 2 - the object area as editable files

- Functions as source (62cbe15): the builder hands every function to one
  run of `newtonscript --compile-records` - the host's own compiler, with
  no ROM image - and the object area still comes out identical; 5480
  top-level functions are `functions/<addr>.ns`; 3784 `alias` lines in
  the manifest say which named object a shared literal is; symbols
  matched whatever their case.  362 functions nested inside others stay
  bytecode.
- Bitmaps as grayscale PNGs at their own depth (525; the 16-byte header
  kept beside each in hex, its pad word not always zero), read back by
  `tools/imaging/png.py`, a pure-Python reader of whatever an editor
  writes (287ce02).  Simple 8-bit sounds as WAV, byte for byte; the 12 IMA
  ADPCM sounds and the 19 ring-tone tables stay opaque (0177c0b).  The 7
  QuickDraw pictures as .pict, the 13 fonts as .ttf (five bitmap fonts,
  eight metric-only) (a07f134).  The tree: 19 MB in 6,500 files
  (6d2b19a); `host.ROMSourceRoundTrip` byte-identical at every step,
  about 25 s.

## 2026-09-30: the ROM-free track, step 2 stage 1 - the object area as source

- How frame maps are shared (`nsfunctions.py --census`): 8336 maps for
  12838 frames, 282 of them supermaps; only 359 shared by more than one
  frame (one `left, top, right, bottom` map carries 1096); 5783 belong to
  NTK code blocks, one per function though their tags are the same; 318
  sit in ordinary slots.  So a frame's map cannot be worked out from its
  slots: maps are named objects (`maps.ns`), each frame's map a fact in
  the manifest.
- `analysis/romsrc.py` (b9cc001): `extract` writes 3038 definitions
  (`objects/NNN.ns`, a subset of NewtonScript literals plus `string`,
  `real`, `binary`, `array`, `map`; shared objects named after the ROM's
  R constants), `maps.ns` and `layout.tsv` (each object's address, path,
  header flags and map), binaries other than strings and reals as `.bin`
  files; `build` lays the area out again, `--check` compares: all 46538
  objects byte for byte.  ctest `host.ROMSourceRoundTrip` (about 5 s),
  build target `romsrc`.  The tree (12 MB, 12,000 files) is generated,
  not committed, until the host builds from it (`docs/rom-free/README.md`,
  "Where the tree lives").

## 2026-09-30: the ROM-free track, step 1 - a round-tripping NewtonScript decompiler (100%)

- `analysis/nsdecompile.py build/MP2x00US --roundtrip --newtonscript
  <newtonscript>` decompiles every one of the ROM's NewtonScript
  functions to source and compiles it back with the reconstruction's own
  compiler, comparing instructions, literals and argFrame byte for byte
  (`docs/frames/decompiler.md`; ctest `host.NSDecompileRoundTrip` over a
  sample).  94.4% at first (b00be8e), 99.7% - 5491 of 5507 - after ten
  rounds (6a1ce06, a2556eb, 952624d, 1749b85, 9011b47, 5061331, b7f32c4,
  12c05b6).
- What it took: locals declared where the ROM numbered them; loops found
  at their tops, quoted paths; in a function of more than 20 variables
  the compiler's variable frame is sorted (`AddSlot` sorts a map past 20
  tags), so locals are named to hash into the ROM's order (the sum of the
  upper-cased characters x 0x9E3779B9), loops' hidden locals included;
  function literals pushed without `set-lex-scope` written as
  `kFunction_` constants; `exists` paths; repeated literals told apart by
  slot; an empty else told from an inner construct ending at the same
  place; unquotable literals built by constants (`kBinaryFromHex`,
  constructors for frames and arrays holding binaries or functions).
- Compiler: the NTK's constant handling behind the host flag
  `gCompilerNTKConstants` - a magic-pointer constant gets one literal per
  name and a reference to a constant is not a receiver reference.
- To 100%, 5507 of 5507 (8b1d0e6, 65648d9, ae17ab4, 7db2775): string
  subclasses and halfword shapes built in the host's byte order (the
  importer swaps them); the "immediates" were native-function frames the
  NTK put in literals (special immediate 0x132, now a constant); a
  foreach's variable closed over by an inner function; the build-time
  closure 0x5acf1d rebuilt by the function that made it
  (`kClosureMaker_...`).  The ctest's 600-function sample requires 100%.
- Step 2 planned in `docs/rom-free/README.md` (e688ad4):
  `nsfunctions.py --census` counts the object area (46538 objects, 2.9
  MB; 10679 shared; 1012 reachable only from the magic pointers or C);
  bitmaps to PNG, sounds to WAV, pictures as PICT, fonts as .sfnt, the
  object graph as NewtonScript under `romsrc/objects/` with a
  `layout.tsv` manifest, and `rombuild.py` proved by a byte-identical
  rebuild of the area.

## 2026-09-30: the modem

- `comms/ModemTool.h` (dd3acd65): `TClassOneModem` (serv 'mods') and
  `TModemService`, whole from 0x5cce0-0x651cc - the AT commands and their
  answers, identifying the modem, connect, listen, answer, hang-up, TAPI,
  and the Class 1/2 fax paths (untested so far); the modem options
  (`ModemOptions.h`, `ModemToolOptions.cpp`); the 214 strings and the
  response table generated by `analysis/modemstrings.py`.  There is no
  CCL script engine in the ROM: `startCCL`/`stopCCL` only block.
- `tools/modem/fakemodem.py`: a Hayes modem at the far end of the host
  serial port with TCP for its line (ATD through a phone book or
  HOST:PORT, ATA with ringing, +++ with the guard time).  ctests
  `host.NewtonModemDial` (the ROM's whole sequence - AT, &FE0V1, I4, the
  config string, ATDT, CONNECT, an echo, the ROM's own hang-up) and
  `host.NewtonModemAnswer` (RING, ATA, CONNECT) pass against it;
  `comms.ModemTool` checks the command builder and parser.
- ROM bugs kept, among them: `UiToA` takes each digit from the low byte
  (300 becomes "304"); command 0x5c's "+FEA=" is thrown away; a result
  code compared with an error number; cellular always marked supported;
  the 'mpro' default reads past the stack; `C2ParsePhoneNum`'s halfword
  count wraps.  `HostOptionLayouts`' '*' copies an option's trailing
  bytes as they are ('rout' numbers, 'mpro' profiles).

## 2026-09-30: a fax sent from the Newton

- `TFaxToolInterface`, `TFaxDriver`/`TFaxDriverData` and
  `InitPrintDrivers` (9c0247a9); `TPrintView` (class 94) and the print
  job's C side, `TNotebook::InitToolbox` calling `InitPrintDrivers`
  (53d281b2); `docs/print/README.md` (20c5e858).
- A note sent with Send('fax) dials `fakemodem.py --fax-answer`, trains,
  sends the ROM's cover page and the note (1728 x 2148, fine
  resolution) each answered MCF, and hangs up; the cover page has its
  header, "Page 1 of 2", "From", the Newton logo; page 2 reads "hello
  from the Newton's fax".
- The cover page's title and rule were cut where the "Sending" slip lay
  on the screen: the host's `TView::SetupVisRgn` went on past the first
  ancestor with a clipper and subtracted that ancestor's front mask,
  where the ROM (0x00267974) takes the clipper's visible region and
  stops - a print view's clipper is wide open, so what floats over it
  on the screen never reaches the page (82db9ab6).
- ctest `host.NewtonFaxSend` (b3187bfb): `fax-send.ns` sends a note
  through the ROM's fax transport to `fakemodem.py --fax-answer`, and
  `tools/modem/faxcheck.py` checks both pages (1728 wide, not blank, the
  cover's title and rule and the note's text inked) and makes PNGs of
  them.  fakemodem reads a DTE's Class 1 frames without an FCS, as they
  come, so it sees the fine resolution the Newton asks for (5d20b626).

## 2026-09-30: the caret's "nowhere"

- The "arrow" over the In/Out Box clock's first digit was stale caret
  bits (8250593c): the ROM's "no caret" is a rect whose top and bottom
  are -32768 (a point's v -32768), where the host used an empty rect, so
  a plain view as the key view (the Setup screen) drew its caret at 0,0
  and the saved bits were later restored there.  `OffsetToCaret`/
  `PointToCaret`, `GetCaretPoint` (the rect's left and bottom + 1),
  `CaretValid`, `DrawCaret` follow the ROM; the caret rect is the ROM's
  11 wide by 12 tall (the host had it transposed).  `test_Views` checks a
  plain key view draws nothing at the corner.
- The default button's outline drawing only its top and bottom is the
  ROM's own: `TView::PostDraw` (0x2685f8) marks a default button with a
  line above and one below.

## 2026-09-30: the printing system's imaging engine

- `fakemodem.py --fax-answer OUT.pbm` (a32f64de): a Class 1 fax machine
  for the Newton to call - CSI/DIS, the DCS read for the page's width and
  resolution, CFR or FTT on the training check, each page decoded by
  t4.py and answered MCF, written out at DCN; `--self-test` against a
  scripted caller (ctest `comms.FakemodemFaxAnswer`).
- `src/print/` (d89f2eb1, library `print`): the `TPrinter` and
  `TDotPrinterDriver` protocols, `TDotPrinter` imaging a page a band at a
  time through the scaling bottlenecks (each shape mapped to the
  printer's dots and drawn into the band through a phantom port, a
  patterned one through a mask), the driver callbacks.  ctest
  `print.DotPrinter` checks shapes pixel by pixel across bands with a
  144-dpi test driver.  `sync_ddk_headers.py` patches three printing
  headers that included "Objects.h" for objects.h.
- Host bug found: `ULong` is pointer-sized on the host, so word-at-a-time
  pixel code written with `ULong*` stepped 8 bytes and ran past the band,
  and `x <<= 1; if (x == 0)` sentinels never fired - such code uses
  `uint32_t` (`romsizes.py` does not catch it).  ROM bugs kept
  (`docs/print/README.md`): among them `TransferShape`'s notOr/notXor/
  notBic loops never advance the mask pointer; `ScaleStdRRect` scales the
  corner oval crosswise on a fax.

## 2026-09-30: ink in pickers, printed ink, key-command widths

- Ink in pickers (96e6c6af): a strokeList item drawn from its bounds at
  most 28 high, and a grid picture with a mask picking no cell over a
  blank part of it.
- Printed ink (38b6bdf8): ink had been left out of printouts; on a
  printer's port a sketch's ink and an ink word in text are now turned
  into outlined paths (`CSRawExpandGroup`, `GenericCSMakePathsGroup`,
  `InkMakePaths`) and framed; the printed pixels match the screen's.
- Key-command widths as the ROM's (6d36d2c9): the modifier icons' width
  added to each item (`GetKeyCommandModifierWidth`, counted twice
  against pickMaxWidth - ROM behaviour kept); the Action menu reads
  "Print Note ⌘P".  The boot sound is kept out of the host's sample
  counts without delaying the boot (`HostSoundSetAside`,
  `HostSoundBootPlaying()`) - the earlier wait had shifted boot timing.
  292 of 292.

## 2026-09-30: the boot splash; pickers' key commands

- The boot splash (c803c9e2): `TNotebook::DrawSplashScreen` (0x14602c)
  paints the screen black with the logo and, in white, "Newton 2.1
  (717006)" and the copyright lines, from `VersionString` (0x146cb8);
  `InitToolbox` then plays the boot sound and starts the international
  utilities, in the ROM's order.  The boot sound had to be left out of
  the tests that count sound samples.  ctest `host.NewtonSplash`.
- Pickers with a keyboard (10fce955): each item's key command
  (`GetKeyCommandInfo`/`GetKeyCommand`) drawn at its right, and a picked
  item's key message sent to the key view.  Found: `PickItem` returns at
  once for "no item" (0x187a84), so a cancelled picker runs no
  `pickActionScript` - the host had.

## 2026-09-30: dates, times and numbers typed as text

- `TDate::StringToDateFields` (0x8de6c), `StringToTime` and
  `StringToNumber` read through the locale's lexical dictionaries
  (a5582247): `ParseString` (0x18176c) finds the longest run of words the
  dictionary knows and walks it a character at a time with the Airus
  `VerifyCharacter`/`VerifyWord`, each character's attribute saying
  whether to gather it or convert what is gathered; `ConvertBuffer`
  (0x181adc) turns it into a field; numbers through the ROM's
  `TNumberParser`; `ReplaceDictionaryHandle` reopens the lexicons on a
  locale change.  The Assistant's "lunch at 1 pm tomorrow" opens its
  slip at 13:00 tomorrow (ctest `host.NewtonDateParse`).
- ROM behaviour kept: a two-digit year goes into the current century
  ("98" is 2098 in 2026); "tomorrow" in a frame can give 31 September;
  the U.S. time dictionary has no seconds; "1,234" reads as 1.

## 2026-09-30: selections follow their text; the caret under a hilite

- A selection follows its paragraph's text (f7913359): `AdjustHilites`
  (0x16a824) moves its ends past an insertion or a removal before them,
  shortens it for a removal at its start, takes it away for one reaching
  into it; `UpdateHiliteArea` remakes the areas whenever the lines are
  laid out again.  NOT YET: the copy of the selected text a
  `TParagraphHilite` carries for a drag.
- `TView::Hilite` (0x2660c4) hides the caret over the view it inverts and
  shows it after - a button pressed over the caret had inverted the caret
  with it (47348851).

## 2026-09-30: 'pixels binaries in the ROM's layout; NewtsCape's JPEG drawn

- A 'pixels binary has the ROM's 0x1c-byte big-endian header on every
  host (checked against ROM 0x415a4); drawing builds a host map from it
  (`qd/Pictures.h`'s `PixelsToPixMap`/`PixMapToPixels`); the store
  compander copies the header as the ROM does - the old host copy had
  also put the bounds at +6 rather than +8 (2d8b7832; 177cd11f restored a
  test the commit had dropped).
- The test servers take free ports (`newton --tcp-echo 0` and
  `HostEchoPort()`, `httpserve.py --port 0` and `NEWTON_HTTP_PORT`), so
  two build directories' tests never meet; the port locks are gone
  (735c506a).
- ctest `host.NewtonNetHopperNewtsCape` (c4382a70): NetHopper's JPEG
  viewer through NewtsCape's converter, its libjpeg on the ARM
  interpreter, the 56x28 icon checked pixel by pixel.
- Typing in a paragraph as the ROM's (45dc7fa7): a key over a selection
  takes it out first, the arrows move the caret across lines and between
  a page's paragraphs (`HandleUpDownKey`), a paragraph emptied by
  backspace goes on key up.

## 2026-09-30: the Newton Internet Enabler built into the ROM

- The owner's decision, and the first intentional edit of `romsrc/`
  (f0f58bbe, ce78858e): Newton Devices, the Enabler and Internet Setup
  follow WorldData in the ROM extension, so every boot has the NIE with
  no store and no `--package`.
- The ROM's loader relocates nothing and never installs a part's
  `_ImportTable` for a part in the ROM, so the builder puts each package
  into the ROM's own form (`packages.py` `rom_form_package`): refs made
  addresses, the relocation applied and dropped, the exports given 28 new
  'fexp entries and the imports resolved to them.
- Found: a package in the ROM has no pkgRef, so the NIE's
  `GetPkgRefInfo(ObjectPkgRef(...)).id` threw in `InetStartUp`; four
  checked five-byte patches (`inetenbl.patches.tsv`).  A copy installed
  over the built-in is kept but not activated, with the ROM's own "already
  in use" notice.  `build --original` keeps `host.ROMSourceCommitted`
  comparing the rest of the tree with the ROM.  The extension grows by
  0x92000 bytes; boot about 0.15 s longer; 18 KB less frames heap free.
  ctests `host.NewtonNIEBuiltIn`, `host.NewtonNIEOverBuiltIn`; 289 of 289
  with the ROM configure, 277 of 277 without.

## 2026-09-30: NewtScape's JPEG decoder runs

- NewtScape's JPEG converter (jpeg10e2.pkg, which calls into the
  NewtScape application nwcp20r2.pkg) is 63 KB of native C - a libjpeg -
  using the ARM's FPA floating-point instructions, which the ROM carries
  out with its own emulator: `armcpu/FPA.cpp` emulates them (DEVIATION),
  with `IsReal`, `IsNumber`, `IsBinary`, `CoerceToInt`, `ThrowMsg`
  answered (bc6500b8; `TestFPA`).  The decoder writes one row past its
  bitmap's end; a data window now reaches to the end of its page and such
  writes are dropped (DEVIATION).
- The decode runs to the end, but the picture's rows come out 20 bytes
  shifted: 'pixels binaries carry the host's 0x30-byte PixelMap header,
  where the ROM's is 0x1c bytes and package code reads the ROM's offsets
  - being changed to the ROM's layout everywhere.

## 2026-09-30: the pen's clicks and the views' sounds

- The sound natives were there; the views' calls were not.  Now, where
  the ROM makes them (b32a26bd): `FClicker` for a tap that places the
  caret, a tracked button, a picker's pick, the pen on the caret, caps
  lock; `FPlaySound` for a gauge's and the on-screen keyboard's sounds
  and the view effects' show and hide.  `HostSoundSamples()` lets a
  script hear what was played; ctest `host.NewtonClicks`.
  `host.NewtonRecorder` turns the pen and action sounds off, which
  otherwise diluted its test-tone check.  `docs/next-steps.md` lists the
  user-reachable NOT YETs.

## 2026-09-30: NetHopper's JPEG viewer without a converter

- NetHopperJPEG.pkg has no decoder of its own: its viewer calls
  NewtsCape's `JPEGConvert:NewtsCape` and answers nil without it.  With
  no NewtsCape, the viewer keeps that nil and `mScaleImage` throws on it,
  so the user sees "Sorry, a problem has occurred. (-48200)" and the
  picture stays a placeholder with its ALT text - as a MessagePad without
  NewtsCape would (58ff61a8; ctest `host.NewtonNetHopperJPEG`).  NewtScape
  is now a fixture; decoding through it is being done.

## 2026-09-30: a paragraph's SetupDone finished

- `TParagraphView::SetupDone` as the ROM's (0x17f5d8, 94c02bb8):
  `CheckStyles` (an ink word, or a face that draws past its width),
  the caches made for a paragraph that calculates its bounds and dropped
  again when its parents do not show it (the walk stopping at a print or
  remote view), none for one that does not (made when first asked, as
  the ROM's other callers do), text flag 0x20 (the first baseline put on
  the page's lines, `AlignToLineSpacing`), `ProcessStyles` (ink words
  read where the view's recognition keeps none; `InPrintOrPreview`).
- Exposed: the host measured a move for `RealDraw` from `fCachedBounds`,
  set only by `CreateAllCaches`, so lines laid out again after a view
  moved were offset twice - Internet Setup's Local IP Address slip lost
  its fields; `FillAllCaches` now notes where it lays them out.
- Reflow no longer cuts a long paragraph that does not calculate its
  bounds - by the agent's reading of the ROM, such a piece has no lines
  when `OffsetPastVisible` is asked; `host.NewtonReflow` expects 3 groups.
- Challenged and completed (334721bc): a note's text *does* calculate its
  bounds, and what cuts it between pages is `FillAllCaches`' clip (0x16bcd0)
  - with text flag 0x800, which `ReflowText` (0x1a5014) sets, only the
  lines within the view's own bounds are kept, else those within what its
  parents show - so `OffsetPastVisible` answers the end of the last whole
  line on the page.  Only a paragraph that does not calculate its bounds
  is never cut (ROM).  ctest `host.NewtonPrintLong`: a 40-line note
  prints on 3 pages, every line whole (`pagecheck.py --lines N`).

## 2026-09-30: live ink and the busy box

- The inker's live ink (c7129677): `TInker::Convert` takes the tablet
  buffer a record at a time (a pen-up rewritten with the pen size and
  the bounds its ink covered), `DrawInk` joins the points reading ahead
  up to 80, `LCDEntry`/`InkThem` read the strokes and wake the
  application; `TLiveInker` draws into a tile of at most 64x64 pixels'
  bytes ORed onto the display, never into the screen's bits.  The busy
  box (`TBusyBox`, commands 0x33-0x37) over `qd/BusyBox.cpp` and the
  ROM's busy picture.  `StrokeTime` does nothing while the inker runs, as
  the ROM's does.  ctest `host.NewtonLiveInk`.
- Found: `gWireRecog` is 1 (read at the RW data's base, 0x0C100800 -
  a report that layout.json's RAM_RW was wrong was a decimal-to-hex
  slip); `TBusyBoxEvent`'s command must be a ULong - as a Windows `long`
  its high half was rubbish and the commands were ignored.
- `host.NewtonKeyHelp` and `host.NewtonInet` wait on conditions instead
  of timers (cb7adb07).

## 2026-09-30: two NIE loose ends

- A new Manual Host network setup showed Ethernet's card picker again:
  Ethernet's `SetupViews` (inetstup 0x1f051) answers a manual
  configuration with its prototype's `newEntryViews`, which from the
  host's definition are Ethernet's; the host's data definition now
  answers `SetupViews` from its own card-less pages (3d1af11d).
- The NIE's connection slip was thought to lack a title strip; it draws
  all its template has - the NIE's own `SetupBounds` makes an envelope
  (the airmail border, a frame, the tab) with no stamp or title, unlike
  the ROM's routing slip; `nethopper.ns` checks the border (3406af97).

## 2026-09-30: the flakes - a world copied short

- The one-off crashes under a loaded parallel run (the boot crash in
  `TUPort::Receive` among them) were heap damage: `TInker` had no
  `GetSizeOf` (the ROM's is unnamed, 0x0038aadc, 0x118 - found in its
  vtable with `vtable.py`), so the inker's task ran on a copy only a
  `TAppWorld` long and its own fields lay past its stack block, putting
  'inkr' into a fork's `TAppWorldState` (215c6602).
  `host.NewtonBigStore.write` crashed in 2 of 30 stress copies before, 0
  of 36 after.
- The dns, echo and stream demos quit when done instead of a fixed 6-8 s;
  the tests sharing the 52372 echo port take a `RESOURCE_LOCK` (933663cb).
- `analysis/worldsizes.py` (ctest `tools.WorldSizes`) checks every task
  world in `src/` answers its own `sizeof`, beside the ROM vtable's
  +0x04: all 30 do (`TCommTool`/`TSerTool` abstract in the ROM); the
  inker was the only one missing.  `host.NewtonNetHopper` takes
  `RESOURCE_LOCK tcp_52381` (e1c26ea1).
- `tools/host/stress.py` (65533334): `--test` builds a test's fixtures in
  each copy's own directory; each run has a directory of its own; a
  fixed-port test's copies run one at a time.  The full suite passes 3
  rounds of 279/279 under `--suite --rounds 3 --hogs 8`.

## 2026-09-30: NetHopper browses

- NetHopper 3.2's native code is Newton C++ Tools code in four
  'nativeModule binaries called through BinCFunction frames (the HTML
  parser, ReadGIF and two small ones), its calls into the ROM anywhere in
  the binary; `gluetable.py`/`pkgns.py` now read such binaries (59
  entries).
- The ARM interpreter (e897aeff, e64499a8): one heap at 0x80000000 that
  outlives a call (`NewPtr`, `malloc`, `operator new` and their frees),
  `LockedBinaryPtr` windows at 0x58000000 kept until the last unlock,
  RefVar/RefStruct, `MakeInt` and the RefArg object functions,
  `NSCallGlobalFn`, the C string library; the package's relocation
  applied to the code binary where the ARM world maps it; binary bytes
  seen big-endian as they lie (a string's characters excepted).
- Bug found (0187f2b1): `TParagraphView::SetupDone` ran the view's
  `viewSetupDoneScript` before laying out a paragraph that calculates its
  height; the ROM (0x17f5d8) lays it out first - NetHopper's pages were
  blank.  The NIE's options are listed in `HostOptionLayouts` (a0c37a37).
- ctest `host.NewtonNetHopper` (52560c3c): `tools/host/httpserve.py`
  serves `src/host/demo/www`; NetHopper opens a URL typed on the keyboard,
  connects over the Host network and draws the page, its GIF decoded.

## 2026-09-30: shapes scrubbed, dragged and scaled; two test races

- The polygon view (aaa84574): `HandleScrub` (a scrub over more than half
  the view removes it - ROM quirk: TView's threshold is three quarters),
  `HitSegment`/`ScrubSegment` (the run of sides a scrub covers taken out),
  drag and drop (`AddDragInfo`, `GetDropData`, `DropRemove`), `Scale`/
  `ScaleInk`/`DrawScaledData`, and a double tap on ink reading it again
  (aeDoubleTap); `test_Views` TestPolygonEditing.
- The package-install ctests waited a fixed 4 s for a package the host
  sends only once the world is up; they now end on `demo/installed.ns`
  (Formulas2 installed) (029fae4e).  walkthrough 2 keeps its card beside
  its store (`HostStoreFile()`), so copies in their own directories stay
  apart (9a42afa5).
- The "^" at a page's top left after a scrub is the new note's insertion
  caret, shown because the host reports a keyboard - the ROM's behaviour.

## 2026-09-30: the month overview and traced selections

- The Dates month overview (ab187149): `DrawMonthOverView` (0x122174)
  and its helpers - each day a gray-framed box, each meeting a black bar
  from its start to its end (7 am-7 pm at half an hour a pixel in a small
  box), the day's notes as icons; ROM bug kept: if asking for the month
  throws, every bar is drawn with the month's first meeting's times;
  ctest `host.NewtonMonthOverview`.
- `HiliteTraced` (1f6e7672; `views/PolygonTraced.cpp`): part of a shape
  selected by tracing along it, the ends snapped to segment starts,
  middles and ends; deleting it cuts the shape (`RemovePoints`' partial
  path, the undoable points command 0x44); `TPolygonView::OuterBounds`.
  ROM bugs kept: `AddInterval` merges an interval spanning several others
  with the first only; `ValidatePoly`'s bounds check sets nothing.  ctest
  `host.NewtonTraced`.
- Picture playback's text, curves and paths were already in: no ROM
  picture uses them (`analysis/pictures.py`).

## 2026-09-30: editing the Host network setup

- Setting the Host network setup's domain name threw -48418: Internet
  Setup's `ValidateTarget` (inetstup.pkg 0x1a001) takes
  `Length(entry.DNSServers)`, and the host's setup had none of an
  Ethernet setup's slots.  `HostLink.ns` now gives it Ethernet's
  `blankEntry` (less the card, configuration 'usingServer), gives its
  data definition that `blankEntry` and calls the prototype's
  `FillNewEntry`, and repairs setups kept from before (94120b30).
- On a restart the host's link was never registered - the store's
  packages are activated before `HostLink.ns` starts, so it missed their
  soup changes; it now looks again two seconds after starting.
- The host's DNS tool keeps the setup's domain ('ddom) and asks again
  with it for a name with no dot the resolver cannot find as it is
  (`NEWTON_TRACE_DNS`).  ctests `host.NewtonInetHostSetup` (and
  `.restart`).

## 2026-09-30: the tablet driver and the inker

- The ROM's `TTabletDriver` protocol and `TabInitialize` (a registered
  "TMainTabletDriver" before the MP2x00's `TResistiveTablet`);
  `TabShutDown`/`TabWakeUp` real, so sleep shuts the tablet down; the
  inker, the 'inkr world `TInker` - woken for each sample, a 50 ms idler
  while the pen is down, the pen modes, the calibration read and written,
  and the ROM's own calibration screen (two corner targets give the scale
  and offset, a third checks them within 10 px, repeated until it
  passes); the script side in `InkerNatives.cpp` (c0d0778f).
- The host's panel `hal/host/HostTabletDriver.cpp` samples newton's
  window, exact under the factory calibration so the mouse is accurate
  out of the box; `HostTabletSkew`/`NEWTON_TABLET_SKEW` put it askew for
  tests; a `--script` run's calibration targets are tapped for it.
  ctests `host.NewtonAlignPen` (a skewed panel lands a tap 30, 4 off;
  after Align Pen it is exact) and `.restart` (the calibration read back
  from the store, no calibration screen).

## 2026-09-30: a fresh store mounts cleanly again

- `HostPrepareStore` makes the Names soup at mount, before the boot's
  NewtonScript has made `vars.userConfiguration`; the soup's modification
  time read the clock, whose zone offset (`RealClockZoneOffset`, since the
  one-clock change) asked `GetPreference`, which throws as the ROM's does
  (0x001290d8).  The ROM never makes a soup that early.  The offset is now
  0 until the user configuration exists (10e8dd06).  No other soup was
  lost: the Cardfile's InstallScript made Names later.  ctests
  `host.NewtonFreshStore` (and `.memory`): a fresh store mounts cleanly
  and has the 15 soups a ROM boot makes.

## 2026-09-30: the rest of a first day

- `src/host/demo/walkthrough2.ns` (6af90e31; ctests
  `host.NewtonWalkthrough2` and `.restart`): every Prefs panel with three
  settings changed, Bold, Undo after a scrub, the on-screen keyboard, the
  home city set to Seattle, Formulas, the minute timer ringing, the
  Dock's picker, the help book, a note duplicated and filed on a memory
  card - and a restart that finds it all.  Found and fixed on the way:
  the Sound panel's empty output picker (24c84fb2) and alarms that never
  rang (47a76c4c, then the year-2010 fix).  The walkthroughs share
  `demo/walkhelpers.ns`; the year-2010 demo is ctest
  `host.NewtonYear2010` (and `.romBug`) (11e253b7).

## 2026-09-30: a bigger internal flash, in a sparse file

- What the ROM allows (`docs/stores/README.md`, "Bigger flash"): chips
  are found by a flash driver (the ROM's own knows three 1-2 MB parts),
  a range's size is chips x chip size, at most two banks and three
  ranges; the read windows (from 0x30000000) meet the write windows
  (0x34000000) at 64 MB - the largest the ROM's code takes unchanged; the
  store's migrated directory entries name at most 1024 blocks, 128 MB.
  128 MB with the write windows moved to 0x38000000 (DEVIATION
  `InternalFlashWriteWindow`, `stores/flash/Flash.h`; nothing on the
  flash changes) (37cb0497).
- The sparse host flash image 'NewtFlsh' (`hal/host/HostFlash.h`): a
  header, a map of 1 KB chunks, only the chunks not all 0xFF stored,
  written chunk before map word so a torn write leaves a readable file;
  new stores are sparse by default - 17 KB at 4 MB, 1.5 MB formatted at
  128 MB, 11.75 MB with 9.9 MB of entries; flat files (Einstein's) still
  open.  `newton --flash-size`/`--flat-flash`, `tools/stores/flashimage.py`;
  ctests `stores.HostFlash`, `host.NewtonBigStore*`, `tools.FlashImage`.
- Bug found: `SDirEnt::IsValidMigratedObjectInfo` was reconstructed as
  `< 0x3FC0 && < 0x3FF` where the ROM's is `<= 0x3FFF && <= 0x3FF`
  (177aeb33).

## 2026-09-30: the year-2010 fix

- The owner's decision: fix the ROM's year-2010 overflow rather than
  shift the host clock (8155b447; `docs/intl/year-2010.md`, DEVIATION).
  The community's fixes, from what their pages say: Avi Drissman's
  Fix2010 shifts the minute-based functions by 16-year "hexades", Eckhart
  Köppen's Patch 71J059 and 711000 move the seconds functions' time base
  (the exact patched offsets are not published).
- Ours: a script's seconds value, which wraps at 2^30 on 5 January 2010,
  is read back as the moment within 2^29 seconds (about 17 years) of now
  it is congruent to (`intl/Dates.h`'s `ClockSecondsFromScriptSeconds`),
  where seconds become a date or a clock value again -
  `TimeInSecondsToTime`, `DateFromSeconds`, `SetTimeHardware`/
  `SetTimeInSeconds`, `SetSysAlarm`; `TimeInSeconds` itself and what is
  already stored are unchanged, and up to 2010 the results are the
  ROM's.  `NEWTON_ROM_2010_BUG=1` keeps the ROM's arithmetic.  The
  28-year clock shift is gone: the clock chip holds the true GMT.
- With the true 2026 clock notes are dated today and an alarm rings once
  (`test_Dates` TestYear2010, `demo/year2010.ns`); with the switch the
  ROM's 1992 comes back.

## 2026-09-30: power

- `src/power/` (d68de1dc; `docs/power/README.md`): the 'pg&e power
  manager world (`TPowerManager`: the batteries by RPC, the power switch
  'powr - every system event handler told, then the application asked to
  sleep, a machine that does not answer in ten seconds taken for hung and
  rebooted - and the backlight button), `CyclePower` (the machine put to
  sleep through generic system call 0x44, alarm-only wakes back to sleep
  through `SleepingCheckFire`), the `PBatteryDriver` protocol (a
  machine's own PMainBatteryDriver looked for first); the newt world's
  'powr, 'pwch, 'dead and 'bats; the battery natives ask the manager by
  RPC, as the ROM's do.
- The host: asleep, the machine waits for the power switch (F12), a tap,
  a key, an alarm or `HostWakeAfter(ms)`; the display blanks asleep and
  washes out under the backlight (F11); the host battery driver reads
  Linux's sysfs, else fresh cells at 100%.  ctests `power.PowerManager`,
  `host.NewtonPower` (the idle timer sleeps the machine and a tap wakes
  it, the switch likewise, the backlight toggles, a battery gauge reads
  100).
- A curiosity: the power-off functions are named for a Japanese office's
  approval process (`PowerOffSoodan`, `JooHooShuuShuu`, `YobiKaiGi`,
  `RingiSho`).

## 2026-09-30: one real-time clock, and alarms that ring

- The host had two clocks that never met: the kernel's real-time clock
  (what every alarm is set on) stood at 1904, and `RealClockSeconds`
  read a base of its own - so alarms never rang.  Now `RealClockSeconds`
  and `SetRealClockSeconds` read and set `TURealTimeAlarm`'s clock, which
  holds GMT, adding the home city's offset and daylight saving as the ROM
  does (0x255578); `TTime::ConvertTo` wraps at 32 bits as the ARM does
  (47a76c4c).  The status bar shows the home city's time (San Francisco
  until Setup or Time Zones sets another).
- DEVIATION (`HostViews.cpp`): the host sets the clock chip to GMT
  brought back by whole 28-year cycles below 2010, so weekdays and leap
  years still match - 2026 shows as 1998.  With the true date the ROM's
  own year-2010 overflow (`TimeInSeconds` past a NewtonScript integer)
  made every alarm fire the moment it was set, in an endless loop.  The
  owner then decided to fix the overflow instead (below).
- The volume gestalt carries the MP2x00's outputs and flags (0x1d), so
  the Sound panel's "Play using" picker no longer throws and the
  Recording panel shows in Prefs (24c84fb2).

## 2026-09-30: a fax received over a Class 2 modem

- `fakemodem.py --fax-call --fax-class 2` (and 2.0) (2e712a16): the ROM's
  Class 2 receive path (ATA, +FDR, +FPTS=1, +FDR) worked as reconstructed;
  ctest `host.NewtonFaxReceiveClass2` receives the page into the In Box,
  the same bytes as over Class 1.  A Class 2 modem hands the page over
  most significant bit first, which the ROM reverses byte by byte; the DC2
  the Newton sends to say it is ready is not a command.  Fax is now done
  both ways over Class 1 and Class 2.

## 2026-09-30: the default boot is the reconstructed data

- The owner's decision: boot from the reconstructed data by default, with
  no hard dependency on the ROM files (32a086d6, d5336a77).
- The default build makes `<build>/romsrc-objects.bin` from `romsrc/`
  (Python 3 and newtonscript, no ROM image), rebuilt only when `romsrc/`,
  the builder or newtonscript changes; `newton` and `newtonscript` boot
  it with no option (`host/HostObjectsFile.h`: `NEWTON_OBJECTS`, beside
  the program, the build's path).  A missing file is explained and fatal
  - no fallback to the image, so a broken build cannot hide behind a
  boot that looks the same; `--rom` boots the image and says so.
- A configure with no ROM image builds and runs; the tests that read the
  image are not registered (`src/CMakeLists.txt` wraps `add_test`).  The
  host demo ctests run on the reconstructed data: 258 of 258 with the
  ROM, 198 of 198 (9 disabled) without; `host.Newton`, the two
  SameScreen tests and `host.NSDecompileRoundTrip` stay on the image as
  the cross-check.
- No-ROM coverage (d1ec7786, 054f56c5): `packages.py` reads the ROM
  extension out of an object file, so `host.NewtonPackage.extract` makes
  Formulas2.pkg from `romsrc-objects.bin` (byte for byte the image's)
  and the 9 package tests run without the image; the 39 unit tests that
  needed only the ROM's objects import the object file (`NEWTON_OBJECTS`).
  No-ROM configure: 248 of 248 run and pass (198 before); with the ROM,
  259 of 259.
- The last run-time read of the image: package native code reads
  `gROMVersion` (0x13dc), now carried as `romsrc/romdata/gParamBlock.bin`
  (`romsrc.py romdata`).

## 2026-09-30: the IR port is always there

- newton installs the host IR chip and the IR comm services on every
  boot (aea67589): with no `--ir-peer` it is a port with nobody in front
  of it (`HostIRChipInstall(nil)` - what it sends goes nowhere, its
  interrupts asked for only while a tool has work), so Beam from the
  Action button looks for a receiver and says "No response." where it
  had answered -26005 (no such service); ctest `host.NewtonBeamNobody`.

## 2026-09-30: a fax sent over a Class 2 modem

- `fakemodem.py --fax-class 2` (and `2.0`) is a T.32 modem running T.30
  itself (6c6ee709); ctest `host.NewtonFaxSendClass2` sends the note
  through the ROM's Class 2 path (`FaxToolClass2.cpp`: +FDT for each
  page, +FET between and at the end), unchanged since it was
  reconstructed, and checks both pages.  The Newton prefers Class 1
  whenever a modem offers it, and never picks 2.0 with a default modem
  profile (`TCMOModemFaxEnabledCaps`' service classes are 0, 1 and 2),
  so 2.0 is covered only by fakemodem's own self-test.

## 2026-09-30: a user's first hour

- `src/host/demo/walkthrough.ns` (08a2e923; ctests
  `host.NewtonWalkthrough` and `.restart` on the same store): Setup, a
  note written and read back, a Names card typed in, Find, a meeting, a
  to-do scrubbed out, the Assistant's "call ann", a note faxed Later into
  the Out Box, filing, the Calculator, the volume - then a restart that
  finds it all.
- Fixed on the way (da528d7b, ecc30aaf; `test_Views` checks each):
  `MakeTextLines` (0xdd234) ends each line's shape at the ascent, so a
  Names card's name is no longer dropped by `AddAllInfoItem`; an input
  line's first baseline sits at viewLineSpacing - 3 (- 4 over 20) and
  only a one-line paragraph is justified vertically (0x10d8d4, 0x10ddc0),
  so input-line text is no longer drawn above its line; a paragraph that
  calculates its bounds grows to its lines in `CreateAllCaches`
  (0x16baa8), so a `MakeTextNote` note is no longer invisible.
- A demo's globals must not have generic names (index, next, open,
  wait): ROM scripts that reference a free variable find them.

## 2026-09-30: the ROM's fonts as editable text

- The 13 'sfnt binaries are sfnt containers with no outlines: five bitmap
  fonts with Apple's bloc/bdat strikes (System plain and bold, Fancy,
  Simple, Casual) and eight metric-only printer fonts (Helvetica and
  Times Roman, four faces each).  Renamed .ttf to .sfnt (6116f016), then
  unpacked by `tools/fonts/newtonsfnt.py` (pure Python) into a BDF file
  per strike and a text file per table, packed back byte for byte on
  build (11734169; the committed `romsrc/` converted, ea150e00).
- What the tables hold (`docs/qd/fonts-sfnt.md`): every strike is index
  format 3 with image format 1, one bit deep; glyphs past maxp's 244 and
  the last end offset are at offset 0 (the missing-glyph box); the ROM
  picks a strike by ppemX and reads only the horizontal line metrics;
  `hsty` is the extra advance each synthesised face adds, read only for
  the metric-only fonts - ROM quirk: subscript reads past its end, into
  the file's padding.  `docs/qd/README.md`'s System strikes were its
  `userSizes`; corrected.
- ctests `tools.NewtonFonts` (all 13 round-trip; edits to a pixel, a
  width, a cmap entry, an hsty value change only what they should) and
  `host.ROMSourceFontEdit` (a pixel flipped in the 9-point System "A"'s
  BDF is the one pixel that changes on screen).

## 2026-09-30: printing to the host

- `THostPrinterDriver` (0d2d4de9; `print/host/HostPrinter.h`) behind
  `TDotPrinterDriver`: each page a 300-dpi one-bit PNG of the whole sheet
  (letter 2550x3300, A4 2480x3508) in `newton --print-dir` (default the
  working directory), written with deflate's stored blocks so it needs
  only the C library; bands of 200 dots, halved to 25 when memory is
  short.  `HostInstallPrinter` adds "Host printer (PNG files)" to
  `AvailablePrinters`, which the Print slip's Choose Other Printer lists.
- `GetNames` and `ExtractNameFromNetAddress` (1f99b702,
  `comms/AppleTalkNatives.cpp`): the Print slip's Printer picker failed
  without them.
- ctest `host.NewtonHostPrinter` (`src/host/demo/print.ns`): a note and a
  Names card printed from their Action buttons by taps alone;
  `tools/imaging/pagecheck.py` checks the pages.

## 2026-09-30: a text shape's baseline

- The In Box item header's two lines lay over each other: the ROM's
  `DrawOneShape` (0xdfd00) draws a 'text shape with its baseline on its
  bounds' bottom, and the host drew it at the top plus the ascent, so
  `GetTitleInfoShape`'s full-height info line landed on the title line
  (1c983e9c; `test_Views` checks the baseline).  Other text moved as the
  ROM places it: "There are no Names in this folder" 3 px lower, the
  button bar's labels 1 px higher.

## 2026-09-30: the system alerts

- `src/alert/` (99c1f26e): the ROM's own alert engine (0x2e7d4-0x30bcc) -
  `TAlertDialog`/`TAlertItem`, the pen tracked through `PollTablet`,
  drawing straight into the screen's bits in the ROM's alertFont
  (`TAlertGlyph` over its bloc/bdat tables; the ARM's big-endian words
  and unaligned loads emulated), `TOSErrorAlertDialog`,
  `TErasePersistentDataAlert`, and the 'alrt world (`TAlertManager`,
  started from `TNewtWorld::MainConstructor` before the card server).
  `pcmcia/CardAlerts.h`: the card reinsert and position dialogs;
  `ReinsertCard` and the card server's alert procs are real; qd's
  `SetScreenInfo` is real.
- ctest `host.NewtonCardAlert` (`card-alert.ns`): a card whose store is
  locked is pulled, "Newton still needs the card you removed..." appears
  (checked with a new `ScreenPixel(h, v)`, snapshot `build/card-alert.png`),
  and putting the card back takes it down.
- Found: a host card's memory must stay at the same address across a
  reinsertion, as a socket's window does; while an alert is up the
  display's updates are held (`BlockLCDActivity`, DEVIATION: no screen
  semaphores on the host), or the application's redraws cover it.  ROM
  quirks kept (`docs/alert/README.md`): the font asked for size 9 as a
  raw value where 16.16 is meant (the smallest strike); a glyph range
  check with && for ||; half-width glyphs at depth 2; button hit
  rectangles offset; alerts taken off the list never freed.
- qd's `LocateEntry` made the ROM's (7a457507, 0xaebec): the search
  stops when the distance grows and does not step past a strike that is
  not one bit deep (ROM quirk kept).  The Setup, Notepad, Names and Dates
  screens are byte-identical apart from the clock and every text test
  passes, so the host had been picking the same strikes.

## 2026-09-30: a received fax shown and turned

- `qd/Tile.h` (c66294d5, ctest `qd.Tile`): `TTile` turns a bitmap too big
  to turn whole (a fax page, 1728x1146) a 64x64 tile at a time -
  `RotTiledBitmap` copies the rows into 512-byte tiles, `RotateTilesR`/
  `RotateTilesL` write the turned tiles and `Untile` them, the progress
  reported through the options' callback, the pixels made on the
  bitmap's store like the original's.  ROM quirk: leftover rows are
  turned only in whole groups of 8, so a fax page loses its last two
  rows.  ROM bug kept: `RotateTilesL` turns the leftover rows wrongly and
  writes up to 512 bytes past the end of the new bitmap - DEVIATION: the
  host drops those out-of-range bytes, which on the device landed in
  whatever followed (a fax page on a store is a large binary, where
  slack would not help; `test_Tile` checks the bytes after it stay
  untouched, 6990690e).
- The In Box shows a received fax (`GetRoot().iobox:Open()`,
  `:ShowItem(entry, 'itemLayout)`) and FaxViewer's rotate turns it
  through `MungeBitmap` -> `RotTiledBitmap`; `fax-receive.ns` snapshots
  both (`host.NewtonFaxReceive`).
- The `host.NewtonNTK` flake did not reproduce under stress.py (18
  copies beside hogs, 5 suite rounds).
- Found: the modem tool changes flow control only after it reads
  CONNECT, so an XOFF in a frame arriving with the CONNECT was eaten
  under the old soft-flow settings and the call's DCN lost;
  `fakemodem.py` now waits 0.2 s between CONNECT and the data, as a real
  modem's carrier training does.

## 2026-09-30: a card with Einstein's layout

- `tools/cards/linearcard.py` (64c294bd): `info FILE` prints a
  TLinearCard image's footer, name and CIS tuple by tuple; `make FILE
  --size MB --cis HEX` writes a blank card with any CIS (the layout from
  its description, no Einstein code copied).  A card with Einstein's
  default CIS - 2 MB of Intel 28F008SA - is recognised, formatted at the
  ROM's prompts and written on (ctest `host.NewtonCardEinstein`).  Not
  yet checked: an image Einstein itself wrote, and ours opened in
  Einstein.

## 2026-09-30: memory cards mount

- The PSS manager's 'pssm world (d7abcf11; `stores/flash/PSSManager.h`):
  `TPSSManager` - `CardAvailable`, `CardGone`, `CardIsSame`, `UIEngine`,
  `Register`/`DeregisterStores`, `GCStores` - making a flash store for each
  device a new card's 'card event names; `stores/PSSInfo.h`.  The newt
  side: `pcmcia/NewtCardEvents.h` (`TNewtCardEventHandler`,
  `HandleCardEvents`) and `newt/StorageCards.h`
  (`StorageCardInserted`/`MountStore`, `StorageCardRemoved`/`UnmountStore`);
  `TNewtWorld` dispatches 'card, 'rstr and 'stor.  `HostMountStores`
  starts the card server before the PSS manager, the ROM's order.
- `newton --card file` (a blank 4 MB card made if missing);
  `HostCreateCard`/`HostInsertCard`/`HostRemoveCard` for scripts.  ctest
  `host.NewtonCard` (`src/host/demo/card.ns`): a blank card goes in, the
  ROM's NewtonScript card handler asks to erase and format it, the store
  mounts ('flsh, slot 0), a soup written on it survives the card being
  pulled and put back.
- Found: without the internal flash `InitPSSManager` never ran, so
  `TFlashStore` was never registered and a flash store could not be made
  by name.  ROM bug kept: `HandleCardEvent`'s 0x6f case replies into the
  message it has just deleted (the host skips the write).

## 2026-09-30: the card server

- `pcmcia/CardServer.h` (caccd716, ctest `pcmcia.CardServer`):
  `TCardServer` ('cdsv') watching the sockets and `TCardProcessor`
  ('cdpr') reading a new card's CIS and offering it to each handler; the
  socket states; the 'card' system event a new card is announced with
  (`TNewCardAsyncMsg`); `TCardDomains` (DEVIATION: no fault monitor - host
  card memory never faults); `InitCardServices`, `GetSocketInfo`, a real
  `GetCardInfo`.  Nothing is detected until the application sends its
  port (message 100).  The test puts a card in, takes it out, puts it in
  again.
- Host bugs found: the socket's `ResetInterrupts` disabled card detection
  (the ROM's keeps it enabled), so a second insertion was never seen;
  `GetVPCPins` had no voltage-sense pins, so every card was bad power.
  ROM bugs kept: `TCardProcessor::DoCommand` checks socket > count rather
  than >=; `GetCardInfo` asks the CIS it has just done, not the card, for
  the next CIS.

## 2026-09-30: a fax received end to end

- `tools/modem/fakemodem.py --fax-call PAGE.pbm` (dded806c) is a Class 1
  fax machine calling: T.30 as the caller behind +FTH/+FRH/+FTM/+FRM, the
  page coded by t4.py.
- `src/host/demo/fax-receive.ns` (97154442, ctest `host.NewtonFaxReceive`,
  about 15 s): the ROM's own 'FaxReceive:Newton transport answers and
  runs the whole exchange - CSI and DIS, TSI and DCS, the training check
  and CFR, the page (201 lines), EOP, MCF, DCN - and the fax lands in the
  In Box, "From "fakemodem fax"".
- Host bug found: `HostOptionLayouts`' 'w' is pointer-sized, but a
  NewtonErr is a C long, 4 bytes on Windows, so 'feom''s bytes after the
  extended option's result were read 4 bytes off and the tool aborted
  (-10007); a new 'l' field kind is a C long.
- ROM behaviour kept: a received page always ends with one bad line
  (`DecodeLine` runs past the RTC into the underflow - well within
  MCF's 5.2%); after MCF the caller's DCN is taken as an unknown phase D
  command and the tool aborts with -22001, which the transport survives,
  the page kept.

## 2026-09-30: the fax tool

- `comms/fax/FaxTool.h` (24d4622f, library `comms_fax`): `TFaxTool` (serv
  'faxs') whole - the ITU-T T.30 procedure over the modem tool one phase
  at a time (A the call; B CSI/DIS/TSI/DCS and the training check; C the
  page, coded by `EncodeT4` or decoded by `TT4FaxLine`; D MPS/EOP and
  MCF/RTP/RTN; E DCN), each step a control request to the modem tool, and
  the Class 2 and 2.0 sequencers; the fax options; `TFaxService`,
  registered in newton beside 'mods'; `EncodeT4`/`T4AddRTC`.  ctest
  `comms.T4Encode`: t4.py decodes a page `EncodeT4` coded.  The training
  check passes within 25% of 1.5 seconds' bytes with a run of noughts at
  least two thirds of it; a page is answered MCF up to 5.2% bad lines,
  RTP up to 15.2%, RTN beyond.
- ROM bugs kept, among them: `TimeOutKillComplete` clears the
  modem-request flag in the wrong word; `GetIdentification` scans back
  past the FIF's start when it is all spaces; `C2ParseDISResponse` never
  parses the eighth parameter; `C2DisFromCapabilities`' last rate test
  answers '0' either way; two phase-B functions read an uninitialised
  "DCS valid" register (false on the host).

## 2026-09-30: memory cards, the first three layers

- The host's PC card (2c50936d, ctest `hal.HostCard`): a card image in
  Einstein's TLinearCard container (`hal/host/HostCard.h`) and a
  `TCardSocket` over it, two sockets (`hal/CardSocket.h` replaces the
  DDK's).
- The CIS (ded9228d, c9862e92, ctest `pcmcia.CardCIS`): every function of
  `TCardCISIterator`, `TPCMCIA20Parser` and `TCardPCMCIA`.
- The memory card handler and the card's store (a470185b, ctest
  `pcmcia.MemoryCard`): `TCHMemModem`, `TCardHandler`
  (`pcmcia/CardHandler.h` replaces the DDK's), the card power manager,
  `TCardMessage`, the host's `TFlashSeries2` (`stores/flash/CardFlash.h`)
  and `TFlashStore`'s card branches - a 4 MB card store formatted,
  written, read back after the card is pulled and put back, and
  write-protected.
- Findings: the ROM's `TCardDevice` is 0x20 bytes because the ARM
  compiler gave its three one-bit fields a whole word, so Ghidra's field
  names for it are three bytes out; `IdentifyCard` needs
  CISTPL_DEVICE_GEO (without it the block size comes out as 1).

## 2026-09-30: the fax page decoder

- `comms/fax/T4FaxLine.h` (bdc0ad06; 0x204698-0x204e34): `TT4FaxLine`,
  the MH code kept in a ring as it arrives (the fill between lines
  dropped), read least significant bit first and decoded a line at a
  time over the ROM's decoding trees (`T4Tables.cpp`, from romtable.py's
  new `ptr` type - tables of pointers into other tables of the run).
  `tools/modem/t4.py` is an MH coder written from ITU-T T.4 alone; ctest
  `comms.T4FaxLine` decodes its page, 200 of 200 lines.
- ROM bug kept: `GetNextBit` pre-increments its read pointer, so the
  ring's first byte after a Reset is never decoded (a real fax machine's
  fill before the first EOL hides it).  The exception it throws on
  underflow is named `evt.ex` itself, so catching it catches every
  evt.ex.

## 2026-09-30: the internal store in the ROM's own flash format

- The flash (9fd409e3, ctest `stores.Flash`): `hal/host/HostFlash`, a
  file in Einstein's layout (writes buffered and flushed at exit,
  15143842), `THostFlashDriver`, `TFlashRange` and its 8/16/32-bit
  forms, `TNewInternalFlash`, `memory/MemoryAllocator`, the host MMU's
  sections.  On-flash structures use a 32-bit `FlashWord`: the host's
  ULong is 64-bit.
- `TFlashStore` (d61974ee, ctest `stores.FlashStore`): the log, blocks and
  directories, transactions and separate transactions, compaction into
  the spare, recovery at mount.
- `TMuxStore` and its monitor (015307a2): the store every task uses.
- The internal store on the flash (b1119750): `stores/flash/PSSManager`'s
  `InitPSSManager`, `gInRAMStore`/`gMuxInRAMStore`, `GetInternalStore`
  answering the mux; `newton --store` is the flash file.  Bug found: the
  host's large-object commit (`JoinStoreTransaction`) read 0x20 bytes of
  a store package's 0x14-byte root, got ObjectOverRun and silently
  skipped the join - `THostStore` saved the objects anyway, and only the
  flash store's recovery, rightly throwing away the unjoined separate
  transaction, exposed it.  225 of 225 ctests.

## 2026-09-30: the comm trace frame and the event collector

- `utility/EventCollector.h` (c6bd3857; 0x002dc18c-0x002dc714): the
  TEventCollector protocol and `THistoryCollector`, a ring of (time word,
  event) entries registered in `gEventTraceBufArray` for a debugger;
  `InitEvents`, which `TLoader::TheMain` now calls.
- `comms/CommTrace.cpp`: the natives of the ROM's "Client Trace" frame
  (@661: `CFInstantiate`, `CFRecord`, `CFDispose`) and `translate`
  through the flatteners.  ctests `utility.EventCollector`,
  `host.NewtonCommTrace`.
- ROM bugs kept: `AddDescriptions` answers false even when it added them;
  `CFInstantiate` gives the collector the count of every trace element
  though only those with a string are entered, and writes it before
  checking the allocation; `translate` throws a stale MemError after a
  translation that went well.  DEVIATIONs: cfrecord on a frame with no
  collector (the ROM calls through nil) does nothing; the time word is
  GetClock's low word, not the counter at 0x0f181800.

## 2026-09-30: protoEndpoint, the 1.x endpoint

- `comms/ScriptEndpoint.h` (b6feda84): `TScriptEndpointClient`
  (0x00067440-0x0006b5c0), protoEndpoint's C++ side, and the 41 CI
  natives - 1.x option frames, synchronous Connect/Listen then
  asynchronous, output through a 1024-byte window with Yield, input specs
  by byteCount, endCharacter or end of packet; `comms/ModemOptions.h`
  ('mdo ', `SetDialingOptionsFromPrefs`); `CNullPipe`.
  `src/host/demo/protoendpoint.ns` (ctest `host.NewtonProtoEndpoint`)
  echoes through `--tcp-echo`.  In NewtonScript `$
` is a carriage
  return (13), which an endCharacter test must match.
- ROM bugs kept: a raw-binary option's bytes are copied from the option
  frame, not its data; the dialing option's five switches get the Ref's
  low byte (true and nil both true); `CIJustListen` passes the options as
  Listen's address; the destructor tests the frame against 0, not nil;
  startCCL sets gCCLState a second time instead of clearing it;
  `AEHandlerProc` gives the exceptionHandler MAKEINT(data) whatever the
  data is.
- Host bug fixed: `TSerialEndpoint::HandlePutReply` did not give the
  client the count of bytes sent (the ROM copies `fPutBytesCount`), so a
  client counting its output never saw it drain.

## 2026-09-30: the NTK inspector

- `comms/NTK.h` (library `comms_ntk`; aceda234, 4885defe): the task-safe
  ring buffer and pipe; `TNTKNub` speaking the 'newt' 'ntp ' protocol
  (connect, code blocks evaluated and answered, package download and
  delete, text, exceptions and the break loop, ...) over a `TNTKTask`
  and `TNTKEndpointClient`; the NTK and serial REP translators;
  `TREPEventHandler`; `NTKStackTrace`; the six natives.
  `TNewtWorld::MainConstructor` now calls `NTKInit()` (0x0030d280) and
  `ResetREPIdler()` (0x0030d29c).  `tools/ntk/inspector.py` is a desktop
  inspector over MNP on port 3679 - it evaluates expressions (through the
  Newton's own `Compile`), installs and deletes packages (ctest
  `host.NewtonNTK`; `--connect 127.0.0.1:3679` interactively).
- ROM bugs kept: `NTKInit` registers `PStdioInTranslator` twice and never
  `PStdioOutTranslator`; the nub's destructor frees the buffers without
  waiting for the task, so an `ntkDownload` straight after
  `ntkListener(nil)` answers -10068 (the demo retries); `ntkDownload`
  deletes a running listener's nub without stopping it; a 'code' answer
  carries the command's length, not the result's.  Host bug found:
  `SetPtrName` on a block from the C library's allocator wrote a Newton
  heap header into the Windows heap (0xC0000374); the translators now
  allocate those blocks from the pointer heap, as the ROM's malloc and
  operator new do (the pipes constructed in place), so they are named as
  on the device (83843786).

## 2026-09-30: the last natives outside comms

- `store:HasPassword`/`SetPassword` (825c01ab) over the ROM's password
  check, which holds a **master key** - a password whose key is
  `c1855223 d339abef` opens every store (`docs/curiosities.md`);
  `GetCardSlotStores` (nil: no sockets, 81391c5c); `RegisterGestalt`/
  `ReplaceGestalt` (a script's gestalt read back in its marshalled order;
  the ROM's leak of the block it builds kept), `BootSucceeded`/
  `QuickLookDone` (the `bootResults`/`bootFailure` files), `UnmountCard`
  (13c7f765); `RepeatInfoToText` (`intl/RepeatText.cpp`) and
  `MeasuredNumberStr` (ROM bugs kept: a whole number too wide answers
  nil; the cut is written into the caller's string) (6607113e);
  `DrawOriginal` (ROM bug kept: the ratio upside down, so the box grows),
  `LoadFontCache` (d0050d50); `DrawExpando` (7998ac73); the serial
  debugger's two natives (`testing/SerialDebugger.cpp`, 726d07f6);
  `store:SuckPackageFromEndPoint` (`packages/EndpointPackages.cpp`,
  `packages` linking `comms_script`; ctest `host.NewtonEndpointPackage`,
  06970bfe); `instance:Dispatch` on a monitor protocol (b72c71b9).
- natives.py 1214 -> 1231 of 1326; ctests `host.NewtonGestalt`,
  `host.NewtonNatives`; 219 of 219.

## 2026-09-30: beaming over the default path

- ctest `host.NewtonBeamIrDA` (43717fe6): with zapCommToolId nil the probe
  answers IrDA and a note goes from one host to the other over 'irda' -
  discovery, the IAS lookup, the LSAP connection - with no code change
  beyond the IrDA stack.
- The 'paperroll note was not lost (508c1b82): a beamed note of that
  class is put away into the receiver's Notes soup at once (the In Box's
  AutoFunction at 0x4b3ef5 calls the Notes app's `AutoPutaway`, as
  autoPutawayEnabled asks) - the ROM's behaviour, governed by the Beam
  preference dontAutoPutAway.

## 2026-09-30: the IrDA stack

- `comms/irda/` (603569db): `TIrDATool`/`TIrDAService` ('irda') over the
  ROM's whole IrDA engine - `TIrStream` and its event blocks (a request's
  block travels down the layers and comes back as its own answer, code +
  1; the glue's run queue drives every state machine from the tool's
  task), `TIrGlue`, the IAS client and server (GetValueByClass on LSAP
  0), `TLSAPConn`, `TIrLMP`, `TIrLAPConn`, and `TIrLAP` - XID slot
  discovery, SNRM/UA with the `TIrQOS` negotiation, the NRM windows,
  RR/RNR/REJ/FRMR, DISC/RD/UA/DM, TEST, the timers.
  `NEWTON_TRACE_IRDA` prints every event and frame; ctest `comms.IrDA`:
  discovery, the IAS lookup, connection, data both ways (a 1500-byte
  message in three I frames), disconnect.
- ROM bugs kept: a second address conflict leaves a discovery hanging; a
  failed put allocation releases requests[n]..[1] (off by one);
  `LSAPLookupStart` releases a block its client still holds when the IAS
  server fails.  Host bug found: device addresses are 32-bit, so the
  ROM's -1 is `kIrAllDevices` (0xffffffff) - with a 64-bit ULong the
  listener ignored every XID.

## 2026-09-30: the ROM source tree's leftovers

- Every function decompiles (a673717e): a greedy solver names a loop's
  hidden locals where the search gave up, names kept under the lexer's
  253-character limit; Cardfile 336 and Connection 417 all source.
- The REx header's checksum is read by nothing in the ROM (28263829):
  `TestForREx` checks only the signatures and id, and the ROM's own
  check for a changed ROM is `CalculateROMREXCheckSums`, computed fresh.
- The 12 IMA sounds are WAV, compressed back byte-identically on build by
  the reconstruction of the ROM's own codec (`newtonscript --ima-expand`/
  `--ima-compress`, 9587ffa4).
- Tables as text where they have structure, each checked against its
  bytes (d4be0a8b): `tonescore` (the 36 touch-tone scores), `shorts`,
  `fixed`, `hexfile` (keyboard layouts, 256-entry tables); 32 files
  stay binary, reasons in `docs/rom-free/README.md`.
- An edit that reorders slots, inserts array elements or renames slots
  needs no `layout.tsv` change (e62f2576; ctest
  `host.ROMSourceEditMoved`).
- The committed `romsrc/` was brought up to date with these by copying
  the changed files from a fresh extraction, still byte-identical
  (b6d918cb, 0347d4ce, df2156f7) - safe only while nobody has edited it
  by hand.

## 2026-09-30: the ROM source tree committed as `romsrc/`

- The owner's decision: the tree is committed and is now the source,
  extracted once, never re-extracted over (ac045347: the tree and
  `.gitattributes` only - its .bin/.png/.wav/.pict/.ttf/.pkg binary,
  .ns/.tsv/.md LF text).
- The build switched to it (50774437): target `romsrc` and fixture
  `host.ROMSourceBuild` build `<build>/romsrc-objects.bin` from it with
  `--relayout`; the no-image boots and the edit tests use it (the edit
  tests on a copy); `host.ROMSourceRoundTrip` tests the extractor into
  `<build>/romsrc-extracted` (target `romsrc-extract`);
  `host.ROMSourceCommitted` reports whether `romsrc/` still builds the
  ROM byte for byte; the builder's working files go to a temporary
  directory, never into the tree.  209 of 209 ctests.

## 2026-09-30: the IR probe

- `comms/IrProbeTool.h` (061d413): `TIrProbeTool` and 'pkir' - connecting,
  four IrDA TEST frames carrying 'prbe' each waited for a tenth of a
  second, then the port switched to ASK for a Sharp offer of protocols
  0xf (or every third time an ENQ), round and round for about two
  minutes; listening, half-second ticks in auto-receive, a TEST frame
  echoed and answered IrDA (8), two ENQs or an offer without IrDA's bit
  answered Sharp (7); the answer read back as 'irpt'.
- `comms/IrSIR.h`: IrDA's SIR framing (`TIrSIR`: BOFs, escapes, the
  CRC-16 low byte first, EOF; the 0xf0b8 residue checked on receive) and
  `TIrLAPPutBuffer`.  ctest `comms.IrProbe`: probe to probe answers IrDA,
  probe to a Sharp listener answers Sharp IR.

## 2026-09-30: a Note beamed from one host to another

- `comms/Beamer.h` (e92e34c): `TBeamer` whole (0x3b6f0-0x3dc10) - Open
  (the probe, then 'irda' or 'slir', or the service zapCommToolId
  names), the endpoint opened in a forked world with the ROM's options,
  the pipe (framed for 'slir'), the item count, a header frame, the
  receiver's room answer and the item as NSOF with the progress gauge;
  1.x Newtons through 'oneO form; the Sharp Wizard path failing -50006
  as on the device (its translators come in a package); `ZapSend`/
  `ZapReceive`/`ZapCancel` as the Beam transport's natives;
  `NEWTON_TRACE_BEAM`.
- `tools/host/twonewtons.py` runs two newtons with their IR ports facing
  each other, each with its own script and expectations; ctest
  `host.NewtonBeam`: `beam-send.ns` sends a note from the Out Box,
  `beam-receive.ns` finds it in the In Box, about 4 s.

## 2026-09-30: the ROM source tree - debug names, new frames, a growing extension

- ListView's functions (8a6d860): its `'dbg1` DebuggerInfo is what the
  compiler makes when variable names are kept (the ROM's own
  `dbgNoVarNames` switch), so they decompile with their real names and
  compile back with names kept (266 of 266); a nested function that
  closes over nothing was still compiled inside its parent in that debug
  build, and is written inline.
- The builder makes maps and symbols for new or changed frames
  (0d28cdb); `edit-test` adds a frame and `host.ROMSourceEditValue` reads
  it back.
- The extension's parts relaid out (f2977b4), the package directories,
  the REx config table and `'fexp` kept in step; `edit-test` grows a
  Cardfile string, every later package moves, and the boot still draws
  the same screen.  The REx header's checksum (0x98e6) is left as it was:
  no obvious sum reproduces it and the host does not check it.

## 2026-09-30: the ROM source tree made editable

- The extension's frames packages from source (ef83602): each package's
  frames part is a tree of its own (`rex/<Package>/`), the package bytes
  around it kept as `.head.bin`/`.tail.bin`, the extension still
  byte-identical.  Every function is verified before it is written as
  source - each tree's functions compiled in one `newtonscript` run and
  compared with the ROM's; those that differ stay bytecode with the
  reason in `bytecode.tsv` (all 5480 of the object area pass; 1071 of the
  packages' do; ListView's 266 carry `DebuggerInfo`, which the compiler
  does not make).  The layout records the parts' alignment, their 0xbf
  padding and ListView's 0xbeacebad gap words.
- `build --relayout` (4e96f01) lays objects out afresh at the sizes they
  now have; rather than generating `ROMConstants.h` (which would tie a
  host build to one layout), the object file (version 3) carries a table
  of moved objects that the importer looks the C++ constants up in
  (`MovedRef`), so an edited tree needs a new object file but no host
  rebuild.  `romsrc.py edit-test` lengthens one string, moving 43566
  objects, and the boot still draws the Setup screen pixel for pixel
  (ctests `host.ROMSourceEdit`, `host.NewtonEditedSameScreen`).
- Files grouped by the root object that dominates them, function files
  named by the path that holds them (`functions/Rbuiltinfunctions.
  AddAlarm.ns`) (5b5d319).  205 of 205 ctests.

## 2026-09-30: Sharp IR

- `comms/SharpIRTool.h` (0f017f4): `TSharpIRTool`, serv 'slir' - the
  packets (lead-in, control, negotiation, data of up to 0x200 bytes with
  a checksum), the ROM's 32-event `NextState` machine, the negotiation,
  ENQ/SYN before each data packet with ACK/NAK and three tries, the two
  timers as delayed messages to the tool's own port; `TIRService`,
  `RegisterIRCommServices`; the five slow-IR options (the ROM's
  `TCMOSlowIRBitBang` defaults bit-banging off where the DDK comment says
  on).  The host IR chip reports the Voyager IR channel's features -
  without `kSerFeatureTxConfigNeeded` the tools never configured for
  output, so half duplex never applied.  `NEWTON_TRACE_IR` prints every
  byte a chip sends, hears or loses.
- ctest `comms.SharpIR`: two chips negotiate protocol 4
  (irUsingSeniorIR, the MP2x00's codename) at 19200 and move stream and
  framed data.  ROM behaviour: one counter numbers packets both ways, so
  after an unframed put a reply is refused as out of sequence (-38006
  after the retries); only a frame's last packet (0xffff) resets both
  ends - harmless for the beamer, which only sends frames.

## 2026-09-30: beaming planned, and the host's IR chip

- Sized with the new `analysis/classsizes.py build/MP2x00US REGEX` (each
  class's code size and how much is reconstructed) (f5580c9): the Beam
  transport (ROM NewtonScript) -> `ZapSend`/`ZapReceive` -> `TBeamer` ->
  the probe 'pkir' (`TIrProbeTool`, switching between IrDA SIR and
  Sharp's ASK) -> 'irda' (about 32 KB) between two 2.1s, or 'slir'
  (`TSharpIRTool`) for older Newtons; the preference zapCommToolId names
  the service outright.  Every tool is a `TAsyncSerTool` on the chip at
  'infr', switched by the 'irlk' option.
- `hal/host/HostIRChip` (1731dbd): a TSerialChip at 'infr' over a TCP
  connection to another host (`newton --ir-peer listen:PORT` /
  `HOST:PORT`); each byte crosses with its modulation, a receiver hearing
  only what 'irlk' tunes it to (both in auto-receive, its status saying
  which came last - the Voyager's behaviour, which the probe relies on);
  half duplex; bytes arriving while it is off are lost.  ctest
  `hal.HostIRChip` runs two chips in one process.

## 2026-09-30: the OS boots with no ROM image

- `tools.PNG` runs the PNG reader's tests (459ac8e).  No bytecode is left
  in the source tree: of the "362 nested functions" only 10 were; the
  rest were bytecode equal functions share (the ROM's build stored equal
  objects once), now written `same("<path>")` - the object the compiled
  function holds at that path - 721 definitions (2915178).
- Step 3 planned in `docs/rom-free/README.md` (bec7fbd): a table of what
  still reads the image.  `romsrc.py build -o` writes one object file -
  the object area, the magic-pointer table (`magic.tsv`) and the
  recognisers' 40 lexicons (`lexicons/`: the first boot without an image
  crashed in `ReplaceDictionary` without them); `ImportBuiltObjects`
  loads it and `ROMBytesAt(address, length)` answers ROM bytes from
  either the image or the file; `newton --objects <file>` (or `--rom`,
  which recognises it).  ctest `host.NewtonNoROM` builds the file and
  boots with no image anywhere to be found, to the Notepad (a55bc3a).
  The `--rom` boot shows the Setup assistant instead, Setup being one of
  the ROM extension's packages, which do not come from the tree yet.
- The ROM extension in the tree (e7d945c): `rex/` and `rex.tsv` cut at
  every config entry and package - the header, `dio`/`gpio`/`ralc`, the
  ten packages as `.pkg` files (kept as the ROM's bytes first: a ROM
  package's frames parts hold ROM addresses; reasons in
  `docs/rom-free/README.md`), `ptpt`/`glpt`/`fexp`/`jump` - carried as a
  block of the object file and found through `ROMRegion`/`ROMAddressOf`.
  The no-image boot now draws the Setup Welcome pixel for pixel as the
  `--rom` boot does (ctest `host.NewtonNoROMSameScreen`,
  `tools/host/samescreen.py`); 201 of 201 ctests.

## 2026-09-30: V.42bis

- `comms/V42bis.cpp` (d091c7e): the ROM's BTLZ coder (`BTEncode`,
  `BTFlush`, `BTDecode`, the bit packing, `SendCodeword`, the inits) over
  its own 0x39d4-byte block, the node arrays big-endian halfwords at the
  ROM's offsets; MNP's class-4 hooks call it.  Cross-checked against
  `tools/dock/v42bis.py`, written from the ITU recommendation
  independently of the ROM - both directions, transparent, compressed
  and alternating, N2 512/1024/2048 with N7 6/32/250 (ctests
  `comms.V42bis`, `comms.V42bisRoundTrip`).  The ROM's arrays hold 2048
  nodes, so N2 is at most 1024 each way with both directions compressed.
- `mnp.py --v42bis` accepts it as the desktop; `comms.MNPV42bis` echoes
  over a live link with (1024, 32) negotiated (9518bc6).
- The 1-in-36 in-session 'lpkg' hang did not recur in 102 stressed copies
  after 12e55a2's host-runtime fixes, whose symptom it matched.

## 2026-09-30: the keyboard passthrough - the docker complete

- The keyboard passthrough (3f611a7): `DoKeyboardPassthrough`,
  `KeyboardProcessCommand`, `ConnDoKeyboardPassthrough`; the desktop's
  'kbds'/'kbdc' keys posted to the key view until 'opdn'/'opca'.  ROM bug
  kept: the last idle's time is never moved on, so once the interval has
  passed `IdleConnection` runs after every command.
  `host.NewtonDockSession` ends by typing "hello!" from the desktop into
  a paragraph.
- 'gpat' (`WritePatches` over `SizeOfPatches`, 78687be).  The docker now
  answers every desktop command but 'rpat'.

## 2026-09-30: the host runtime's livelock - two host bugs, the ROM innocent

- `TPMIterator::Init`, `TULockingSemaphore` and `TForkWorld`'s mutex all
  match the ROM (Init releases the world mutex before it waits).  Two
  host bugs made the livelock (12e55a2):
- `SemaphoreOpGlue` retried a semaphore op whenever its exit switched
  tasks, where SWIBoot (0x003adf04) retries only one that blocked
  (`gCurrentTask` nil after `DoSemaphoreOp`): a `TULockingSemaphore`
  wake-up was raised twice and a satisfied wait waited again, so the fork
  mutex and `gPackageSemaphore` handed a wake-up round for ever.
- `IsSuperMode` (0x00394410) answered false at interrupt level, so the
  serial receive interrupt's `GetGlobalTime` (`TSerTool::IHRequest`) made
  a real system call that overwrote the interrupted task's r1/r2 - a
  fork's start `Receive` - so `Fork` failed with -10048 and `GetPackages`
  threw on a changed interpreter.  `gHostInterruptLevel` now makes
  `IsSuperMode` true in `HostDeliverInterrupts`, and a system call from a
  handler is refused.
- `test_HostRuntime`, `test_HostInterruptSources`, ctest
  `host.NewtonDockGetPackages` (a script polling `GetPackages()` every
  tick while the docker loads a package): 54 of 54 copies beside 8 hogs;
  before, an unstressed crash 2 in 3 and a hang 2 in 6.
- Seen on the way and checked: a fork whose start fails deletes its
  family's mutex - a ROM bug, kept (1bbe3cd).  `ForkInit` (0x000cb2e4)
  clears only `fIsMain`; `TForkWorld::TaskDestructor` (0x000cb618) picks
  the main world's branch by `fRunsMain`, still true in a fork until it
  forks; `TUTaskWorld::TaskEntry` (0x0025ba94) destructs on every
  failure, so such a fork runs `MainDestructor`, deletes the parent's
  shared `fMutex` and decrements `fWorlds` it never added.

## 2026-09-30: 1.x entries, selective restore, and a desktop's slip

- `ConvertEntry` (a 1.x entry through its owner's conversion frame; ROM
  quirk kept: with no owner `fOwnerApp` becomes 0, not nil, so it is never
  looked up again) and `IsDuplicateEntry` (the first plain index less the
  slots the ROM's table at 0x00472c1d lists, else `_uniqueID`, with
  `ConnectionDupValidTest`) (0dc5104).
- The Connection app's own read/write natives (`WriteCommand`,
  `ReadCommand`, `ProcessBuiltinCommand`, ...) (17c9f78); ROM bug kept:
  `WriteCommandHeader`'s "no data" flag is the integer 0, not nil.  A
  desktop's 'dslp' slip is found and tapped headless and answers 'slrs'
  1; while it is up its idle's 'helo' waits 10 s on the busy docker and
  is dropped, as the ROM does.
- Test fix (fb877ba): the controllable clock jumped to the next deadline
  whenever every task was idle and ran MNP's timers out while the Python
  peer was still sending; the serial and MNP tests use the real clock.

## 2026-09-30: the rest of the docker's commands

- Package restore and removal ('rpkg' `DoRestorePackage`, 'rmvp'
  `DoRemovePackage`), 'ginh' (the inheritance frame), 'gsyn' (the sync
  options), 'test'/'rtst' echoes, remote function calls ('cgfn'/'crmf'),
  the Connection app's slips ('dslp', 'islp', 'gpwd'), the desktop's
  protocol extensions ('pext'/'rpex'), 'ress' (a0966b4).  ROM bug kept:
  `TestRefMessage` writes its header twice.  `dock.py --session` echoes,
  reads the 13-class inheritance frame and the sync options, calls
  Max(3, 7) on the Newton, installs and removes an extension, and removes
  and reloads a package.

## 2026-09-30: the docker backs up soups and lists packages

- 'csop' (CreateSoup), 'cdsp' (CreateSoupFromSoupDef, swallowing
  evt.ex.nosoupdef as the ROM does), 'snds' (SendSoup), 'bksp'
  (BackupSoup: entries changed since the desktop's 'stme' sent whole,
  the rest as runs in 'bids' - an id, minus the count after it, 0x8000
  to end, a 'base' first when an id does not fit a short; 'ndir' for an
  unchanged soup), `GetBackupCursor`, `CheckCancel`, `FinishSequence`
  (cc1b30a).  ROM bugs kept (`docs/curiosities.md`, "A backup that cannot
  be cancelled"): `CheckCancel` returns when 90 ticks have already passed
  since its last look, so after the first 1.5 s of uptime it never looks
  again; `BackupSoup` never keeps the base its 'base' announces.
- 'gpin' (GetPackageInfo over `TPMIterator`, answering 'pinf') (1235149).
  `dock.py --session` makes a soup, adds three entries, backs it up
  (bids [0, -2, 0x8000]), sends it, removes it, and finds the package it
  loaded in the list.

## 2026-09-30: the docker's cursor and entry commands

- `TCursorArray`; the cursor commands ('qury', 'cmap', 'goto', 'crsr',
  'move', 'next', 'prev', 'rset', 'rend', 'cnt ', 'whch', 'cfre'), the
  entry commands ('rete', 'rcen', 'adde', 'auni', 'cent', 'dele',
  'esou'/'dsou', 'sver') and the id lists ('gids', 'gcid'), over
  `GetEntryFromID`, `WriteEntry`, `ReplaceEntryContents`,
  `AddChangedSoup`, `ShouldBackupEntry`, `GetSoupIDCount` (8a2af65).  ROM
  bug kept: when `WriteSoupIDs` fails to add an id it adds it again to
  get the error it throws.  `host.NewtonDockSession` opens a cursor over
  Notes, adds an entry, finds its id, reads, changes and deletes it.

## 2026-09-30: the docker's store and soup commands

- Stores ('gsto', 'ssto'/'ssgn', 'sdef', 'gdfs', 'ssig', 'ssna') and
  soups ('gets', 'ssou'/'ssgi', 'gsin'/'cinf', 'gind'/'cidx', 'sinf',
  'ssos'); ROM bug kept: a 'SystemScratch soup is "forgotten" by storing
  0 rather than nil.  `tools/dock/nsof.py` is NSOF for the desktop side;
  `NEWTON_TRACE_DOCK` traces the commands each way.  `dock.py --session`
  lists the stores, makes Internal current with its 15 soups and reads
  the System soup's info (9bd3a3a).
- The `host.NewtonDockSession` flake (2 in about 40 under stress.py),
  traced with per-thread stack samples: a livelock between the script's
  task in `TPMIterator::Init`'s semaphore (the demo polling
  `GetPackages()`) and the docker's forked world in
  `TForkWorld::AcquireMutex`.  `dock.ns` now waits on the docker's own
  slots (5d366de): 6 of 6 copies in each of 5 rounds beside 8 hogs.  The
  lock order itself is still open.

## 2026-09-30: drawing speed

- Measured first: `src/host/demo/drawbench.ns` (Names, Dates, Extras
  opened and closed, the Notepad scrolled and redrawn, 20 rounds; the
  processor time from a new `HostCPUTime()`) and `tools/host/profile.py
  <pid>`, a sampling profiler: `RgnBlt` 77% inclusive, the per-pixel
  helpers about 60% self; then the host display driver's `Blit`.
- The oracle: the pixel-at-a-time blitter kept as `BlitPixelsSlow`
  (`NEWTON_QD_SLOW=1`, `SetQDSlowBlitter`); ctest `qd.Blitter` draws 240
  random scenes both ways (every verb, the 16 pen modes, patterns,
  `CopyBits` at depths 1/2/4/8 with masks, overlapping and stretched,
  `ScrollRect`, complex clips, maps with edges mid-byte) and compares
  every byte - a planted one-pixel error shows in 65 scenes;
  `test_Screen` checks the display driver the same way.
- `BlitPixelsFast` (DEVIATION, performance): the maps and pattern looked
  up once per call, pattern rows once per row, one combined visibility
  row, byte moves for aligned same-depth copies, packed copy rows; the
  display driver's `Blit` through tables of grays (9b68f08, bb12f7d,
  ab8af8f, 2067c01, b95cb60, ea502ea).  drawbench: 11.0 s to 3.4 s of
  processor (1.6 s in an optimised build); a Notepad redraw 18.9 ms to
  6 ms.

## 2026-09-30: the docking session, and the ROM's DES

- `utility/DES.h` (628b899): the ROM's DES - the key schedule, the
  rounds, the nonce calls, `DESCharToKey` - tables from romtable.py.  It
  is not standard DES (each key half is shifted one bit left before PC1,
  so the published vectors do not match), so `utility.DES` checks it
  against the ROM's own `DESEncodeNonce`/`DESDecodeNonce`/`DESCharToKey`
  run on the ARM interpreter over the ROM image (26 blocks, 7
  passwords).  `DESCharToKey`'s OR quirk kept as a ROM BUG
  (`docs/curiosities.md`).  `tools/dock/newtondes.py` is the desktop's
  copy.
- The docking session (3afbdea): Connect's 'dock' branch - 'dock',
  'name', 'dinf'/'ninf', 'wicn', 'stim', the password exchange - and
  `DoConnection`'s command loop through `ProcessCommand`: packages,
  session kinds ('ssyn', 'rrst', 'rins', 'dsnc'), 'stme', 'stim',
  'wicn', 'opca'/'opdn', 'cvbo', 'helo', 'dres', 'unkn', protocol
  extensions; `ReadRef`/`WriteRef` over NSOF; `ConnRetryPassword`,
  `DESCreatePasswordKey`.  `dock.py --session` docks with the empty
  password and loads a package in the session (ctest
  `host.NewtonDockSession`).

## 2026-09-30: the desktop connection loads a package end to end

- `host.NewtonDock` (01c53cf): `dock.ns` sets the Connection app's
  autodock address to serial and calls `autodock()`; the Newton connects
  over MNP to `tools/dock/dock.py` and says 'rtdk' (version 9), dock.py
  answers 'lpkg' with a fixture package, the docker installs it and says
  'dres' 0, dock.py says 'disc'.
- Missing and added: `ConnBuildStoreFrame` (with `StoreGetPasswordKey`
  in `stores/Soups`).
- Bug found: an option a script makes is laid out as the device's
  big-endian 4-byte words, but the host's option classes have
  pointer-sized fields, so the serial tool set its speed to 4 out of the
  app's 'siop' (0.4 bytes a second).  `comms/HostOptionLayouts.h`
  (DEVIATION) rewrites 'siop', 'mnpn', 'mnpc' and 'eter' word by word
  both ways.  Hardened (914d086): the table lists all 26 option classes
  the host constructs (pointer-sized words signed and unsigned, 4-byte
  enums, halfwords, bytes; the host TCP tool's 'itrs'/'ilpt' passed on as
  they are), a script's option with data no table lists is reported once
  per label on stderr (`NEWTON_QUIET_OPTIONS` hushes labels), and ctest
  `comms.HostOptionLayouts` fails on an unlisted class or a field list
  that does not add up to the class's host size.
- `CommManager.cpp`'s `SetReply(0xC)` calls are `sizeof(TAESystemEvent)`
  (60335af); `romsizes.py` reports `src/comms` clean with `--lp64`.

## 2026-09-30: an audit of ROM byte counts sizing host structs

- `analysis/romsizes.py` (`tests/test_romsizes.py`) scans for hex sizes
  given to message, allocation and copy calls - also through a variable
  assigned a few lines before, as the sound bug hid - and says whether the
  struct holds anything pointer-sized on the host (`ULong`, `Long`,
  `Ref`, pointers, `TObjectId`, `ArrayIndex`, `TRegister`): WIDE, NARROW
  or UNKNOWN; `--lp64` treats `long` as wide as on Linux (9fb8718).  On
  the tree before 6aef861 it flags exactly the sound server's three reply
  sizes; outside `src/comms` it finds nothing else, and the 23 unknown
  hits are byte buffers or all-byte records.  In `src/comms`,
  `CommManager.cpp`'s three `SetReply(0xC, event)` are right on Windows
  but would truncate on an LP64 host.
- The recording node's rubbish error on Stop is the ROM's: `InitNode`
  (0x1e494c) allocates the codec state and never sets its error and
  state words - commented and kept.

## 2026-09-30: the desktop connection, layer 4 part 1 - TDocker

- `TEzEndpointPipe` and the modem navigator (4567d7a); `CBufferPipe::Init`
  now makes both segments - a virtual call had cut its decompile short
  (118b200).
- `comms/Docker.h` (library `comms_dock`): `TEzPipeProtocol` (the 'newt'
  'dock' headers), `TDocker` - Connect ('rtdk' 9, then 'lpkg'),
  DoConnection (forking the world), the package loader's session
  (`CompatabilityHacks`/`ReadPackage`: `SuckPackageThruPipe`, 'dres',
  then 'lpkg' or 'disc'), stopping and aborting - `TDockerDynArray` and
  the protocol extensions (the Connection app's `SetupEndpoint` wanted
  `InstallAnyProtocolExtension`), and 13 `Conn*` natives
  (`RegisterDockerNatives`) (cdb5e39).
- `newton --serial-port port|none` (default 3679, loopback only) starts
  the FIQ timer, the host serial chip and the serial and MNP services at
  boot (ctest `host.NewtonDocker`).

## 2026-09-30: the Sound Recorder plays to the end

- The recorder stayed at "Playing...": the sound server answered a pause
  or stop with the ROM's 0x20/0x14 bytes, which on the host (a
  pointer-sized `ULong`) stopped short of the node id and position, so
  Stop reported nothing played, the recorder never cut its recording to
  length (`SetRecordingLength`), and Play played the whole 64K buffer.
  The sizes now come from the struct (`kSndShortReplySize`,
  `kSndNodeReplySize`, DEVIATION; 6aef861).  `demo/recorder.ns` waits for
  the playback to finish; `host.NewtonRecorder` requires "finished: Ready
  to play or record".

## 2026-09-30: the host demos wait on conditions

- `tools/host/stress.py` (`tools/host/README.md`): copies of one ctest
  at once, each with its own store (`--test NAME --copies N`), or whole
  `ctest -j` rounds (`--suite --rounds N`), beside CPU hogs (`--hogs N`)
  (0bceee7).
- `src/host/demo/common.ns`, loaded with `HostInclude()`: `tapAt`,
  `typeKey`, `waitFor` (a condition asked four times a second, "waited in
  vain" past its limit), `walkSetup` (the Setup assistant by page).  The
  handwriting demos wait for the page to show what was written (55-76 s
  down to 6-14 s), the rest wait on what they need and end with
  `HostQuit()`; every converted ctest requires "<name>: done" and fails
  on "waited in vain" (4db2463, 138a9b9).
- The host tests' summed time 896 s to 359 s; a full parallel ctest
  131-165 s to 104-119 s, 186 of 186; each converted test 6 of 6 copies
  beside 8 hogs.

## 2026-09-30: the desktop connection, layer 3 - MNP

- `TFramedAsyncSerTool` ('fser: DLE framing and CRC; 8118a0e), `TMNP`
  with class 5 compression and `TMNPService` ('mnps; 350a8c4, b879aa5),
  read from the disassembly because the decompiler merges tail-called
  functions (RetransTimeOut ran into XmitLT).  `tools/dock/mnp.py` is the
  desktop end of the link; ctests `comms.MNP`, `comms.MNPLongHeaders`,
  `comms.MNPClass5` - the Newton originates the link, as when docking.
- ROM quirks kept: a failed CCB allocation answers noErr; a speed
  sub-parameter other than 1 is counted but not read past; XmitLD sends
  the whole 10-byte LA buffer for the 8-byte LD; the kill flags in
  KillPutComplete/KillGetComplete look swapped; the current 'mdct option
  is read without checking there is one; a virtual Disconnect nothing
  calls.  V.42bis's coder (0x25ce5c-0x25dab0) NOT YET.

## 2026-09-30: the flaky host tests pinned down

- Reproduced under load (copies in parallel beside CPU hogs); the
  scripts now wait on conditions (aec6fe3, 7591dc0).
  `host.NewtonThirdPartyPackages` checked the drawer before the queued
  packages (and their fonts) had arrived; `host.NewtonInetSetup` started
  before the NIE's service registry and HostLink's host network were
  there; `host.NewtonThirdPartyApps` hung in NewtHack.
- NewtHack's hang is faithful: unregistered Mahjongg seeds the one
  random-number generator with `TimeInSeconds() mod 5 + 1`;
  `TimeInSeconds` (seconds from 1993 in a 30-bit integer) overflowed in
  2010 and is negative, so one second in five the seed is 0, with which
  every `Random(lo, hi)` answers `lo` - and NewtHack searches for ever for
  a free square for its second staircase.  A real Newton set to today
  would do the same (`docs/curiosities.md`).  The test gives NewtHack a
  seed of its own.
- `HostQuit()` ends a run from its script, so `--headless` seconds are a
  limit: ThirdPartyPackages 56 s to 18 s, ThirdPartyApps 154 s to 110 s.
  A full parallel ctest: 182 of 182.

## 2026-09-30: the desktop connection, layer 2 - the serial tools

- `hal/FIQTimer.h` (the machine's fast timers) and `TDelayTimer`
  (`hal/DelayTimer.cpp`) (ctest `hal.FIQTimer`, 53914aa).
- The name server's resource arbitration, NOT YET until now - an
  endpoint's Bind failed with -10005 without it (c8e8e5d).
- `comms/SerialTool.h` (library `comms_serial`): `TSerTool` claims a chip
  through the registry and the arbitration, `TAsyncSerTool` streams bytes
  between two TCircleBufs from the chip's interrupts, the 'aser service
  is `TAsyncService`; an 'aser endpoint echoes "hello" and 1000 bytes
  through the socket (ctest `comms.SerialTool`, 9f2d072).  ROM bugs kept:
  `SetEventEnables` clears fIntMask's output-done and input-ready bits
  (masking with the event mask, not its complement);
  `SetOutputFlowControl` sets the modem interrupts before recording the
  new hardware-flow setting; the first byte of a repeated break-framed
  frame is not masked to the data bits.
- Host bug found: the host chip must deliver a desktop's bytes at the
  line's speed - a socket's whole window at once overran the tool's
  512-byte buffer (a soft overrun, -18003).

## 2026-09-29: the desktop connection, layer 1 - the serial chip over TCP

- `hal/HALSerialChip.h`: the DDK's TSerialChip and PSerialChipRegistry
  re-expressed, methods virtual in the ROM's dispatch order (not named
  SerialChip.h: the V1 DDK header would shadow it); `SerialChipRegistry.cpp`
  is the ROM's PTheSerChipRegistry - eight slots, ids 0x80 + slot, a
  chip named to the name server by its location, a service's default
  chip in the config server's "DefHWLoc", FindByOption over a
  TCMOSerialChipSpec, the ROM's no-op 'slot loop in FindByLocation kept.
- `hal/host/HostSerialChip.h`: `THostSerialChip` (DEVIATION, hardware),
  the external port 'extr' whose wire is a TCP socket on localhost:3679
  (Einstein's): a desktop connecting raises DCD/DSR/CTS, bytes reach the
  tool's receive interrupt and leave from its transmit-empty interrupt,
  polled every 5 ms as a host interrupt source (ctest
  `hal.HostSerialChip`, 371b3ae).

## 2026-09-29: comms, round 11 - an NIE bug confirmed on its own ARM

- `NEWTON_NIE_ON_CPU` leaves the NIE's natives unregistered, so a whole
  host session runs its own ARM on the armcpu fallback.  With it the -48404
  thrown at link shutdown was confirmed as the NIE's own: `DoEvent_Loop`
  computes level - 1 on a context its own action (the link manager's
  CleanUp, disposing the manager) has emptied - commented NIE BUG (kept)
  in `ProtoFSMLoop.cpp` (163e4c6).
- The Host network setup's pages drop Ethernet's card picker
  (`viewsToDisplay`'s 'cardData and the new-setup pages' card child)
  (efb3e2b).

## 2026-09-29: comms, round 10 - Internet Setup and protoEndpointFSM

- Internet Setup driven on the host (`src/host/demo/inetsetup.ns`, ctest
  `host.NewtonInetSetup`, 5bac85a): "Host network" is listed and opens,
  and New / Generic Setup / "Connect using" offers it beside LocalTalk,
  Modem and Serial.  What stopped it, all in `HostLink.ns`: a
  LogicalService needs an `excludeFrom`; a setup is shown and edited
  through the data definition its class names, one per physical layer,
  offered only when its `DependenciesLoaded` is true - so the host
  registers `HostNetwork:host`, proto'd from Ethernet's, with Ethernet's
  view definitions.
- protoEndpointFSM (`src/host/demo/inetfsm.ns`, ctest
  `host.NewtonInetFSM`, 037b2a3), taken from the 'Inet Protos:NIE unit:
  connects, echoes "hello", disconnects.  A machine made from the proto
  needs its own `fsm_private_states`, even empty.  The host link services
  now answer Release, so the link manager's CleanUp completes and goes
  back to idle.

## 2026-09-29: the third-party apps used for real

- `src/host/demo/thirdparty-apps.ns` (ctest `host.NewtonThirdPartyApps`)
  opens each of RPNcalc, Daleks, Mahjongg, NewtHack and Register from its
  Extras icon, taps it and takes a snapshot: 7 Enter 8 + shows 15; the
  Dalek player steps; Mahjongg is let turn the screen and a matching pair
  is taken off (144 to 142), its natives on armcpu; NewtHack plays two
  steps, its native running each turn; Register's Program picker picks
  (dcae3e0).
- Found and fixed: `TView::RecalcBounds` was transcribed inverted (ROM
  0x2652a4: the bounds are set when viewBounds converts and the
  children recalculated always), so a view moved by `SyncView` left its
  children behind - Mahjongg's tiles-remaining digits after rotating
  (8c8184a).
- armcpu answers every ROM entry the fixtures' native code reaches that
  the host has (123, 5dde85e), `TranslateException` over the ARM
  exception record and `StrEndsWith` (8a40206); not answered: `Debugger`,
  `EnableFramesFunctionProfiling`, `GetGlobals`, `PublicFiller_236`.

## 2026-09-29: comms, round 9 - the NIE end to end over the host's own link

- The oracle is counted: all seven groups of `test_NIEProtoFSM` agree
  run on the NIE's own ARM code under armcpu (which now answers the 123
  ROM entries the fixtures' native code reaches, 5dde85e) and on the
  re-expressions (2ae6d73).  The one failure left was the test's: a host
  stand-in registered at an unused offset, which the ARM code jumped
  straight into.
- `ictl`: `THostLinkService`/`THostLinkTool` answer every
  connection-control option with success (DEVIATION, 225fb90).
- The host's link (6cca01f, DEVIATION): `comms/host/HostLink.ns`,
  compiled in by `src/cmake/EmbedText.cmake` and started from newton's
  PreMain hook, watches the "Packages" soup and, once the NIE's
  `InetServices:NIE` exists, registers a physical and a link service
  answering each step the link machine asks for, and a "Host network"
  setup in the "Internet Setups" soup (made the default link when there
  is none).  It never calls `InetStartUp` - doing so from the watcher
  hung package removal.
- `src/host/demo/inet.ns` (ctest `host.NewtonInet`): `InetGrabLink` runs
  the NIE's link state machine to connected, `DNSGetAddressFromName
  ("localhost")` answers 127.0.0.1, a TCP endpoint on the link echoes
  "hello", and `InetReleaseLink`/`InetDisconnectLink` take it back down.
- Found: the NIE's globals appear only after a "Packages" soup change
  and a procrastinated call, so a script must wait for them;
  `NEWTON_TRACE_PACKAGE_NATIVES` lists a package native with nothing
  registered (f1aa955).

## 2026-09-29: comms, round 8 - the whole protoFSM, and an oracle

- The printer `f` (0x14649, 15 KB) re-expressed, so all 19 of the NIE's
  protoFSM natives are host code: `ObjectToString({a: 1, b: "x", c: [2,
  'y], d: {_parent: 'hidden}, e: nil})` gives `{<1> a: +1, b: "x", c:
  [<2> +2, 'y], d: {<3> _parent: <ignored>}, e: nil}` - the + on a
  positive number is the NIE's own (e5047e4).
- `test_NIEProtoFSM` runs every group of checks first on the package's
  own ARM code through `src/armcpu` with nothing registered, then on the
  re-expressions: the queue group agrees; the others wait on three ROM
  entries armcpu does not answer yet, so that phase is advisory
  (05c78ba).
- Host bug fixed on the way: `NEWTON_TRACE_EXCEPTIONS` recursed without
  end when printing the thrown data itself threw (ab28683).

## 2026-09-29: the ARM interpreter, round 2

- NewtHack's five-argument native runs (ctest `armcpu.NewtHack`,
  8589946).
- Objects in a code binary come back as host objects (symbols interned,
  strings' UniChars swapped, binaries, arrays' slots translated; frames
  NOT YET), and exception data crosses both ways (a ref as a RefVar, a
  message as a C string copy; an uncaught ARM throw goes out to the host
  translated back; `ThrowRefException` handled by name) - ctest
  `armcpu.PackageNativeCPU` over hand-assembled natives (2804e11).
- `NativeEntry` on another code binary's function answers a callback
  that runs it as the interpreter would - its host re-expression, else a
  new CPU run (7e8021a).
- Survey of the 19 fixture packages (`docs/armcpu/README.md`, "Which
  fixtures have native code"): NTK native code in Mahjongg, NewtHack and
  the NIE's `modmsup` and `inetenbl` (all the same NTK runtime: 128
  stubs, code from 0x29ec); protocol parts only in the NIE's packages
  (5773a7b).

## 2026-09-29: comms, round 7 - the NIE's protoFSM re-expressed

- `analysis/ntknative.py <pkg> <holder> --rom BUILD` lists an NTK
  native-compiled NewtonScript function as statements (which RefHandle
  each stack slot holds, the literals, the outgoing arguments;
  NativeEntry's fast path elided) (4a8227b, 658ef2a).
- `src/thirdparty/nie/`: 18 of the protoFSM's 19 native functions
  re-expressed and registered through `frames/PackageNatives.h` - the
  queue, `DoEvent`/`DoUniqueEvent`/`DoEvent_Check`, the engine view's
  idle, the ancestor collectors, the periodic events,
  `KillPeriodicEvent`, `ProtoClone`, `ObjectToString` and its trim, and
  `DoEvent_Loop` (18980 bytes, tested with a whole machine of native
  methods) - over `NIERuntime.h` (the variable lookup, global calls,
  the arithmetic fast paths, try/onexception) (a91a24e, ebe10ae,
  ee223dd, cd06c72, 5949830, c50f5b4, 0c3c7b7).  NIE bugs kept:
  `ProtoClone` reaches itself through the variable `f`; `DoEvent_Check`
  ignores its argument.  The test asserts no fallback is installed and
  that the registry answers each offset (3d97eca).

## 2026-09-29: the ARM interpreter for packages' native code

- `src/armcpu/ARMCPU.h`: `TARMCPU`, an ARMv4 interpreter (ARM state, the
  StrongARM's set with the long multiplies), no Newton dependencies,
  memory through a callback interface, calls out through traps (test
  `armcpu.ARMCPU`) (509082e).
- `analysis/gluetable.py`: 0x018xxxxx is the ROM's public jump table
  (`gROMPublicJumpTable`, physical 0x13000-0x15e0c, 2947 entries) mapped
  at 0x01800000, each entry a branch into a named private jump-table
  slot; `--package` shows which a package's stubs reach, `-o` generates
  the adapter's table.
- `PackageNativeCPU.h`: `InstallPackageNativeCPU`, the seam's fallback,
  installed by `TNewtWorld::MainConstructor` (6a87bc8).  Refs are 32-bit
  handles into a per-call table the collector sees, immediates pass
  unchanged; `RefHandle`s, `RefVar`s and the stack in an ARM arena;
  `BinaryData`/`Slots` are live windows; the ROM image at 0 (NTK's
  runtime reads the version words at 0x13dc).  Calls out answered by
  name (about 90) or as the host's natives through `ResolveNativeFunction`;
  NTK's exception frames with ARM-side setjmp/longjmp.  Mahjongg's two
  native-compiled functions run and the game deals its 144 tiles (ctest
  `armcpu.Mahjongg`).

## 2026-09-29: comms, round 6 - the package-native seam and NTK's glue

- `frames/PackageNatives.h` (f7fcc8b): a package's native-compiled
  function (a 0x232 array or a binCFunction frame) runs a host
  re-expression registered with `RegisterPackageNative` (keyed by the
  code binary's length, its FNV-1a hash and the offset, so it survives
  the package loading anywhere), else the fallback
  `SetPackageNativeFallback` installs, else throws
  `kNSErrNativeNotReconstructed`.  `TInterpreter::CallCFunction`
  reconstructed (ROM 0x002f4da8).  Test `frames.PackageNatives`.
- NTK's glue decoded (874b041): package native code calls the ROM
  through `ldr pc,[pc,#-4]; .word 0x018xxxxx`; the ROM maps 0x01800000 +
  4k onto a table of branches at ROM 0x13000 + 4k (0x13000-0x16000, just
  after the jump table), each into a jump-table slot - the only base
  that lands every entry on a slot.  `pkgdisasm.py`/`pkgns.py --rom
  BUILD` name the calls; it confirmed the DNS tool's `OptionAt`,
  `RemoveOptionAt`, `InsertVarOptionAt`.
- Native-compiled NewtonScript's version-checking routines resolve on
  2.x to the ROM's own support (`GetGInterpreter`,
  `TInterpreter::IsSend`, `GetReceiver`, `GetImplementor`,
  `SetSendEnv`) (ef1672b).

## 2026-09-29: comms, round 5 - the flatteners and the streaming endpoint

- The NIE's DNS tool replaces an answered record through
  `TOptionArray::RemoveOptionAt`/`InsertVarOptionAt` (identified by their
  arguments - NTK's glue table at 0x018xxxxx is not yet mapped onto ROM
  symbols); the request's array is the client's own, so it may grow.
  The host tool does the same, so a record asked for with the NIE's
  empty names comes back whole (caa1644).
- `CPtrPipe` (`utility/Pipes.h`), `CRefPipe` (`stores/RefPipe.h`) and the
  flatteners `PFlattenPtr`/`PUnFlattenPtr`/`PFlattenRef`/`PUnFlattenRef`;
  the endpoint's `'frame` form (`echo.ns` sends a frame and reads it
  back).  ROM quirk kept: `PFlattenPtr` starts at offset 4 whenever
  there is a header.  DEVIATION: its block is `NewPtr`'d where the ROM
  mallocs, its callers asking `GetPtrSize` and freeing from the pointer
  heap (dd09202).
- protoStreamingEndpoint: `TEndpointPipe` (`comms/EndpointPipe.h`),
  `PStreamInRef`/`PStreamOutRef`, `TStreamingEndpointClient`,
  `TStreamingCallBack` and the four `CIS*` natives
  (`comms/StreamingEndpoint.h`); `InitTranslators` registers all ten in
  the ROM's order; `PipeCallBack::Status` given the signature its one ROM
  subclass uses.  `stream.ns` (ctest `host.NewtonStream`) streams a
  300-element frame out and back with progress every 512 bytes (729142e).

## 2026-09-29: the port-region audit

- `analysis/portfields.py` checks every `src/` use of a port's
  visRgn/clipRgn against the ROM function it cites (Ghidra's `GrafPort`
  lacks `QD_Gray`'s word, so its `clipRgn` is the ROM's visRgn and its
  `fgPat` the ROM's clip): OK / DIFFERS / NO-PORT, the last checked in
  the disassembly.
- Six more swaps fixed (19fd089): `TMonthView::HandleClick` and
  `TEditView::ValidateCaret` restored the saved visRgn into the clip
  (after a calendar tap the clip stayed replaced - `test_Views` now
  checks both regions after one), `TRootView::RestoreBitsUnderCaret`,
  `DoCaretClick`, `TInkWordGlyph::DrawAt`, `ZoomRect`.  68 functions
  checked, 62 were right.

## 2026-09-29: comms, round 4 - the host's DNS service

- `analysis/pkgns.py`: a package's NewtonScript listed and disassembled
  where it lies in the .pkg (`--functions`, `--disasm`, `--refs`), and
  its NTK native-compiled functions (`--natives`, `--native-disasm`)
  (72b809c).
- The `dnst` service (`comms/host/HostDNSTool.h`): the NIE's `dnsq` +
  four `rrcd` option request (op 1024) answered through the host's
  resolver; not found is the NIE's own -60791.  `src/host/demo/dns.ns`
  (ctest `host.NewtonDNS`): "localhost" to 127.0.0.1 and back (9f784a6).
- Bug found: a script's own `'sid '` option is two big-endian longs,
  which the host read as host words (a garbage port, -10015); the
  translators now convert it (DEVIATION).
- Finding: the NIE's protoFSM engine (`DoEvent`, the 19 KB
  `DoEvent_Loop`, the event queue, ...) is native-compiled - 19 functions
  in one 61 KB binary of ARM - so `InetStartUp` stops at its first call.

## 2026-09-29: the book reader, round 4 - the thumbnail's clipping was the host's

- A page thumbnail showed only its top-left 17x23 pixels.  First taken
  for a ROM bug from the decompile; checked against the disassembly it
  was two host transcription errors: the ROM's `GrafPort` has `visRgn`
  at +0x24 and `clipRgn` at +0x28, and Ghidra's decompile names +0x24
  `clipRgn`.  `ViewIntoBitmap` sets its fresh port's `portRect` and
  visible region (0x3f2f8, 0x3f30c), and `TRemoteView::RealDraw` saves
  the visible region, maps it back into the page's coordinates for the
  scaler's mapVis and restores it (0x1a67c4, 0x1a684c, 0x1a6978); the
  host had both on the clip.  Thumbnails now show the whole page;
  `books.Copperfield` checks the right and lower halves (eead505).

## 2026-09-29: comms, round 3 - a script's endpoint talks TCP (M3)

- Templates read back in the device's byte order with `'array` fields
  (`ConstructReturnValueFromDevice`, `UnmarshalArray`; 1aae5dc).
- `TNewScriptEndpointClient` and its 22 `CINew*` natives
  (`comms/NewScriptEndpoint.h`, `RegisterCommsNatives`): requests
  synchronous or queued to `completionScript`, errors to
  `exceptionHandler`, output by form, the input spec (byteCount,
  endSequence, end of packet, filters, binary targets, receive options,
  `partialScript`/`inputScript`) (676f8e5).  The newt world starts the
  comm manager, the host services and the translators (DEVIATION: the
  loader does it on the device).  `newton --tcp-echo port` and
  `src/host/demo/echo.ns`: bind, connect, "hello" back through a 5-byte
  termination, an asynchronous line back through an end sequence,
  cancel (the pending receive reported as -16005), disconnect (ctest
  `host.NewtonEcho`).
- Bugs found: the translators' bad-typelist error is -54011, not -54005;
  the endpoint's buffers mixed the host's malloc with the pointer heap's
  ReallocPtr/DisposPtr, crashing the first Output.  ROM bug kept: an
  asynchronous Bind never reads its options back (the wrong word of the
  bind event) and leaks their array.

## 2026-09-29: the book reader, round 3 - the remote view and page thumbnails

- `views/RemoteView.h`: `TRemoteView` (classes 87/88), made by
  `BuildView` - it hides its one child and draws it itself, scaled into
  its own bounds keeping the aspect ratio (the scaling undone if the
  drawing throws); printing a full page it draws only what the print
  form covers (2db2779).
- `PageThumbnail` builds the ROM's thumbnail template (from the page
  template's `thumbnailScript` or the page's blocks) as a `TRemoteView`,
  which Copperfield draws into a 60x80 bitmap; `books.Copperfield`
  checks it (b3f9b77).  Found: text drawn under `TQDScaler` comes out
  about a third of its width.

## 2026-09-29: the book reader, round 2 - the search, and Copperfield reads a book

- The search (`src/books/Search.cpp`): `TLibrarian::Find`/`CuFind` over a
  book's hints and the `FiveBitASCII_Adobe` table (`BookTables.cpp`,
  romtable.py), `TextSearch` (a hit only at the start of a word, the
  result titled by the words around it), `FindContentBySlot`,
  `FindPageByValue`/`BySubject`, `TurnToContent`, `AddInkMarks`.  ROM
  bugs kept: a book without hints is never searched; a partial match
  loses the character that broke it ("aab" does not contain "ab");
  `FindPageByValue`'s first-page stop is per page (d8bab4a).
- `PageContents`, `PageScroll`, `ZoomView` over `qd/ZoomRect.cpp`'s
  `ZoomRect`/`FixStep` (db6b82d).
- Copperfield opens a book (the help book under another ISBN, put in by
  `BookAvailable`), turns to page 5, scrolls, keeps its place in the
  Library soup and takes a bookmark (ctest `books.Copperfield`,
  d2a2812).  The title overlapping a help page's first line is thought
  to be the ROM's own layout (help pages are laid out for Tiny Tim), not
  confirmed.

## 2026-09-29: comms, round 2 - the endpoint, the marshalling and the translators

- The NIE's option layouts read out of its own native code with the new
  `analysis/pkgdisasm.py` (part 4 PInetToolCE, part 10 TDNSTool): `itrs`
  address + big-endian port, `ilpt` port + a byte defaulting to 1, `itsv`
  a long 1 = TCP / 2 = UDP, `ilid` a long defaulting to -1 - the table
  and the evidence in `docs/comms/README.md` (d60be75).
- M2: `CMGetEndpoint`, `TEndpoint`, `TEndpointEventHandler`, the endpoint
  events, `TSerialEndpoint` and its request blocks; `comms.Endpoint`
  runs Open to Close against a TCP echo server (83ebf98).
- Marshalling out, `MarshalArguments` (`frames/MarshalOut.cpp`): script
  values into a block by a template, big-endian; ROM bugs kept - a
  `'char` field writes the address of the converted bytes, a binary goes
  as a real (8960879).
- The frame translators (`comms/Translators.h`, library `comms_script`):
  `PScriptDataOut/In`, `POptionDataOut/In`, `GetDataForm`,
  `InitTranslators`; a `'service` frame becomes a `'sid '` option
  (ffb0bed).
- `host.NewtonThirdPartyPackages` was seen failing once ("missing:
  [|Internet Setup|]") in another build; it passed four runs in the comms
  build and runs no comms code, so it is suspected to be a race on the
  last install, not proven.

## 2026-09-29: the book reader, round 1 - the help book opens and reads

- `src/books/`: `TLibrarian` (`gLibrarian`, the Library soup,
  `BookAvailable`/`BookRemoved`, `vars.findApps`) and the `'book` part
  handler `TBookPartHandler`, registered by `TNewtWorld::MainConstructor`
  with `RegisterBookNatives`; `TNotebook::Constructor` calls
  `InitLibrarian`.  The ROM's help book installs at boot and gets its
  Extras icon (`SetupROMHelpBook`).
- `Outline.h`: `TOutline`/`THelpOutline` (view classes 102-107), built by
  `BuildView`; `RefreshTopics`, `TopicByName`, `ScrollToCurrent`.
- `Pages.h`: `PageTurnTo`, `PageTurnToSpread`, `PageTurnAway`,
  `MakeBlockView` - a page's blocks made views; `AddToContentArea`,
  `TurnToPage`, `HiliteBlock`.  26 book natives bound.
- `views`: `TView::SoundEffect`, `TruncateText`; `FCloseX` no longer
  static; `views` and `books` link each other.
- `tinytim:OpenHelpBook` shows the topics, "Learn the Basics" opens and
  "Erase text, writing, or drawings" draws its text and picture (ctests
  `books.Library`, `books.HelpBook`).

## 2026-09-29: comms, round 1 - the comm tool and manager over the host's sockets

- The owner's decision: networking goes to the host's TCP/IP stack
  through host implementations of the NIE's services, not a TCP/IP stack
  of our own or the NIE's ARM code.  The plan with sizes is
  `docs/comms/README.md`.
- Options (`TOption`, `TOptionArray`, `TOptionIterator`), `CBufferList`
  and `CShadowBufferSegment` (`utility/`), `TCommTool` whole with
  `StartCommTool`/`ServiceToPort`/`OpenCommTool`, the comm manager
  (`TCMWorld`, `CMStartService`), and the host's `inet` service and TCP
  tool (`THostTCPTool`, a `TCommTool` subclass: only connect, listen,
  get, put and termination are host code) over `hal/host/HostSockets.h`
  (a plain C interface built without the Newton include paths, library
  `hal_host_sockets`).  M0: the tool itself echoes through a local TCP
  server; M1: `CMStartService` hands back an open tool that does.  ROM bugs
  kept, among them `ImportConnectPB` checking the wrong pointer and a lost
  disconnect event.  Found: the host clock standing still lets
  `TaskMain`'s timeout countdown reach 0 ("no timeout"), so a polled tool
  re-arms it.  Commits `19d8e59`, `5f26289`, `45890d6`, `1ec804b`.

## 2026-09-29: third-party packages install and uninstall (the owner's fixtures)

- Stored apps came in as extensions: the Extras drawer's
  `HandleNewPackage` reads `GetPkgRefInfo(pkgRef).parts` as soon as a
  package is stored, before it is activated, and the host only had a
  part's frame once the part was imported at install - now imported on
  demand and reused by the install (`aa7fe7c`), and such provisional
  areas go with their package (`f85988a`).
- `SuckPackageFromBinary` read from a binary it had not locked, so a
  collection while storing moved it and garbage was stored (Mahjongg,
  Daleks, Times refused with -10401) - locked as the ROM's `TObjectPtr`
  does (`69e8ac8`).
- The 'font part handler (`TFontPart`, `InitFontLoader`; fonts into
  `vars.fonts` and out again) (`eef305e`); `PackageContaining` through the
  domain manager (the NIE's later parts lie beyond where the host looked),
  `ObjectPkgRef`/`ObjectPid` for a part's objects (`226f0cb`);
  `TCardPartHandler` for 'cdhl parts, and unregistered protocol parts named
  on stderr with `classinfo.py --package` listing them (`3b73f9c`); docs
  and `host.NewtonThirdPartyPackages` (`63b583d`).  MDaleks1 is refused as
  the ROM refuses it: a second package of the same name.

## 2026-09-29: the text engine, round 6 - pages; finished

- Pagination (`e3d153b`): `TXPageFrames` (a frame per page, rows of
  `fColumns`, a 5-pixel gutter), `TXMultiFrameFormatter`/`TXPageFormatter`
  (lines moved between pages after each edit; several functions read from
  the assembly), page breaks (a character 10 ends its page, the table of
  breaks kept and streamed), `TXNewtPageFrames::Draw`, `GetCountPages`.
  ROM bug kept: the edit note has room for two pages, the display records
  every page in view, so with three or more showing it overflows into
  `gTXParagCtrlChars` (the globals kept in the ROM's order so it fails the
  same way).  `txpages.ns`, `host.NewtonTXPages`.
- The mark left after a scrub (`0e50447`) was the caret; behind it a host
  bug: live ink was drawn into the screen's pixel memory where the ROM's
  inker ORs it onto the display only, so the caret's saved bits put
  scrubbed ink back.  Live ink now goes to a scratch map ORed onto the
  display (the host screen driver honours `srcOr`); `TRootView::PostDraw`,
  `TController::UpdateInk` and `CleanupStrayInk` redraw ink still waiting
  to be read.
- `analysis/protousers.py` (`4e1fc6d`, `0eb34da`): protoTXView has no
  users in the ROM or its packages.  Stale NOT YETs removed (`bda15b6`).

## 2026-09-29: the text engine, round 5 - clipboard, gestures, text on a store, the ruler bar

- The clipboard and drag and drop (`04db04e`): Copy makes a clipping of
  the selection, Cut copies and deletes undoably, Paste puts the front
  clipping in over the selection; a press on the selection drags it out,
  a drag inside the view is a move; a drop is re-read into text and
  styles, anything else becomes a picture run.
- The gestures (`c5f370f`): a scrub deletes, with a poof, the selection
  it lands on, else lines it covers at least 30%, else the characters or
  words it spans; the caret gestures insert a space or a return, or
  delete a character.
- Text kept on a store (`774136e`): after `SetStore` the text lives in a
  large binary; Externalize/Internalize carry it as `txText` and a chunk
  table; the finder searches it; the stream factory puts undo data of 4K
  or more into a large binary on the first store.
- The ruler bar (`9b9b1f0`): drawn from the ROM's own ruler pictures;
  justification and spacing icons, tabs dragged in, along or off, the
  margin and indent markers - each an undoable paragraph change.
  `test_TXStream` updated for the real large-stream path (`7576a16`).
- `txview.ns` / `host.NewtonTXView` cuts, pastes, scrubs, stores 2100
  characters and reads them back, puts ~4K of undo on the store and uses
  the ruler.  Found: a page is the view's height unless `SetGeometry`
  gives one; the ROM's memcpy is its memmove.  ROM bugs kept: a picture
  dragged out gets a drag rectangle partly from a stale stack word, some
  ruler tab changes carry a stack value, a drag that changes nothing
  loses its list of changes.  Left: pagination.

## 2026-09-29: the sound server, round 5 - GSM, and the Sound Recorder recording through it

- The GSM 06.10 full-rate coder - the ROM's compiled Toast library,
  transcribed function by function (`sound/GSM.h`; the library's unnamed
  static helpers cited by address; tables from the ROM's initialised data,
  `GSMTables.cpp`) - and `TGSMCodec` over it, registered in the ROM's order
  (mu-law, IMA, GSM, DTMF).  ROM quirk kept: an all-silent subframe is
  scaled by 6 instead of 0 in the lag search (no effect on the output).
  `test_GSM`: 33-byte frames with the magic nibble, 13-bit samples, a
  voice-like signal back at correlation 0.999, silence silent,
  deterministic, a bad frame refused - not yet bit for bit against the
  standard test sequences.
- The Sound Recorder records through it: 98% of the headless demo's
  playback is the test tone (47% before, when the "GSM" frames held raw
  samples).  Commits `5c3a5ab`, `30b4a57`.

## 2026-09-29: pictures finished - the plan as next-steps.md carried it

Rounds 1-4 of finishing pictures (commits in each item below; round 4
also fixed the heap damage it had caused - `RgnBlt`'s mask buffers were
sized for one bit per pixel after region masks were made at the port's
depth).  The section as it stood when pictures were finished:


The owner asked (2026-09-29) for the pictures to be finished.  What the
machine's own pictures use was measured first
(`analysis/pictures.py build/MP2x00US`, which walks every 'picture in
the ROM and the extension's packages opcode by opcode): 30 pictures, and
between them only bitmaps (BitsRect/PackBitsRect), clip regions,
comments, the pen size and short lines - all of which `DrawPicture`
already plays.  Text, curves, paths and pixel patterns only ever appear
in pictures the machine *records* itself: `MakePict` (the ROM's one
caller is the credits' `creditPict`, `MakeText` shapes recorded into a
picture) over `OpenPicture`/`ClosePicture` and the recording branches of
every standard proc.  So the order is recording first, then what
recording produces.  Sizes are `callgraph.py` lower bounds (not done):

1. DONE (`3ef412d`) **Recording**: `OpenPicture` (788 B), `ClosePicture`, `KillPicture`,
   `PutPicOpcode`/`Byte`/`Word`/`Long`/`Rect`/`Point`/`Data`/`Rgn`,
   `PutPicVerb` (the pen, patterns and oval size written only when they
   changed), `PutPicPat`/`PutPixPat`/`PutPat1Data`/`PutPixMap`/
   `PutColorTable`, `CheckPic` (the clip region), `EqualPat`, and the
   recording branches of `StdRect`, `StdRRect`, `StdOval`, `StdArc`,
   `StdPoly`, `StdRgn`, `StdLine`, `StdBits`, `StdComment` - about 2.5 KB
   plus the branches.  Test: a picture recorded and played back to the
   same pixels.
2. DONE (`be66d0e`; the text objects' other operations and scaled
   drawing NOT YET) **Text in pictures**: playing it (`DrawPicText`, `TextCleanup`,
   `NewText`, `CallDrawText`, `DisposeText`, `InvalCachedTextInfo` - 1 KB)
   and recording it (`StdText`'s `DoPutText` 2.5 KB, `UpdateLayoutState`).
3. DONE (`64a793c`) **`MakePict`** (`FMakePict`, `CommonMakePict`,
   `SetStandAloneBoundsInViewsRecursively`) - the credits' picture made
   and drawn.
4. DONE (`3f1d0f8`) **Curves and paths**: drawn and recorded (`MapCurve`/`CallCurve`/
   `StdCurve`/`DrawCurve`/`FrCurve`/`GetCurveBounds`/`OffsetCurve`/
   `ScaleCurve`/`PutPicCurve`/`EqualCurve`; `MapPaths`/`CallPaths`/
   `StdPaths`/`DrawPaths`/`FrPaths`/`FramePath` and the path walker/
   `GetPathsBounds`/`OffsetPaths`/`ScalePaths`/`PutPicPaths`) - about 3 KB.
5. DONE (`a2f0ceb`) **Pixel patterns of type 1**: `ConvertPixPat` (340 B) and its
   converters.
6. The neighbours a picture draws through: arcs of less than a full turn
   (`Shapes.cpp` - DONE, `fd38560`) and italic (`Text.h` - DONE,
   `cdfd8c8`).
7. DONE (round 3) **`TQDScaler`** (0x00196018-0x001973c8, about 5 KB): a picture (or
   any drawing) under a transform that scales.
8. DONE (round 4: `6ed07c2`, `fb762cc`, `e622a1b`, `0734071`, `0e10570`)
   **The ROM's own blitting of pictures and text**: `StretchBits` whole
   (`SetupConversion`, the `Combine*`, 33 row stretchers, the blit modes
   under region masks - now at the port's depth, as the ROM makes them);
   text composed a style run at a time into a slab and stretched
   (`DrText`/`DrTextChunk`, with outline and shadow, the broken underline,
   gray text through `MakeGrayText` and a font spec's `color`);
   `CalcTextBounds`; `DrawShapeScaled` for bitmaps not at 72 dpi; a
   `colorData` entry chosen and its colour table made a gray table.

Pictures are finished.  Left, and recorded as NOT YET where they lie:
`TGrayShrink` (the view protocol that shrinks an anti-aliased one-bit ink
word into grays - the ordinary stretch stands in, as on a ROM with no
implementation registered), a text object's layout numbers (0x400) and
`TextArrow` (0x2000), `ZoomRect`, a `MakeBitmap` kept on a store.

## 2026-09-29: pictures, round 4 - the ROM's text drawing, CalcTextBounds, DrawShapeScaled

- `StretchBits` as the ROM's (`6ed07c2`): the row stretchers, converters,
  combiners and blit modes, transcribed through `transcribe_words.py`.
- Text composed as the ROM composes it (`fb762cc`, `qd/DrText.cpp`):
  `DrTextChunk` ORs a style run's glyphs into a one-bit slab at the
  strike's size, works bold, italic, the underline (broken by
  descenders) and outline/shadow on it, and `StretchBits` it onto the
  port - or ORs straight into the port for plain srcOr text.  The mode is
  the options' (srcOr with none), not the pen's.  `CalcTextBounds` and
  the 0x200 operation; `TextBoundsInfo` +0x10/+0x18 are the leading and
  the vertical advance.
- Host bug found: every region mask was made one bit per pixel, where the
  ROM makes it at the port's depth (`InitRgnRec`); on the four-bit screen
  `StretchBits` through a complex visible region lost most of what it
  drew (the Notepad's icons, the credits' text).  Fixed, and `RgnBlt`'s
  mask buffers sized to match - the first cut of that overran them and
  damaged the heap for every booted run until it was caught with
  `NEWTON_HEAPCHECK`.
- A font spec's `color` made the style's pattern (`0734071`), gray text
  through `MakeGrayText`; `fFontPattern` is 0 for none, as the ROM clears
  it, not nil.
- `DrawShapeScaled` (`e622a1b`): `DrawIntoBitmap` at a bitmap's own
  resolution; `GetFramBitmap`'s entry choice and gray table (`0e10570`).
- Pixels that changed: the scaled-map demo's stretched text (the slab is
  stretched whole rather than each glyph, nearest pixel); a descender row
  below the strike's `minAfterBL` is clipped (typing.ns's "y"); text in
  srcCopy now blanks its slab's rectangle; `test_Text`'s pen-mode check
  became an options-mode one.  Pictures are finished bar `TGrayShrink`.

## 2026-09-29: the sound server, round 4 - byte order, the microphone, the Recorder driven

- 16-bit samples big-endian in memory on every host - a frame's samples,
  codec and DMA buffers - read and written as numbers through
  `sound/SampleWords.h` (converters, resamplers, mixer, IMA and mu-law,
  DTMF), swapped only at the host driver; a recording kept in a soup entry
  reads and plays the same (`test_PlaySound`).  No DEVIATION needed.
- The waveIn microphone (`host/win32/HostAudio.cpp`, a ring the driver's
  record step drains without waiting); `newton --microphone-tone HZ` for
  the headless one.
- The Sound Recorder driven through its own buttons (`demo/recorder.ns`,
  `host.NewtonRecorder`: Rec, 2 s, Stop, Play; the status line at each
  step).  Found that it records through `TGSMCodec` (next).
- Commits `938decb`, `29b1d2e`, `9103d09`, `77266e1`.

## 2026-09-29: the text engine - protoTXView with its 39 methods

- Round 1 (`3a06b6e`, `3c413b6`, `ccfdf89`, `f9bc46a`): `TXOffset`, `TXRun`/
  `TXRunRange`, `TXRulerRange`, the helpers, `TXLinesHeights`.
- Round 2 (`c27fefb`, `f2e1ca2`, `8e9e996`, `ade7ff9`, `9269a3a`,
  `71d34a6`, `b12ae2e`, `da24b22`, `f01e06b`, `9ba0071`): QuickDraw's
  text-object questions (`qd/TextObject.h`: `CharToPoint`, `PointToChar`,
  `GetTextObjField`), the text and graphics runs, `TXStyledText`,
  `TXLine`, the frames and frame formatters, `TXFormatter` (reflow after
  an edit equals formatting from scratch).
- Round 3 (`c88636a`, `2b2b689`, `3908395`, `2fc557f`): `qd/ScrollRect.h`
  and `qd/LocalToGlobal.h`, `TXDisplay`, `TXHilite`, `Textension`.
- Round 4 (`0e2b6d9`, `708e265`, `42cce1c`): the containers
  (`TXContainer`, `TXStdContainer`, `TXLocalContainer`,
  `TXPrivateContainer`, `TXNewtContainer`), the edit commands with undo
  (`TXCommand`, `TXEditCommand`, `TXKeyCommand`, `TXMoveTextCommand`,
  `TXReplaceTextCommand`), `TXView` (class 108) with
  `TXNewtDisplay`/`TXNewtHilite`/`TXNewtPen` and `TXBinaryChars`, and all 39
  `protoTXView` methods; `txview.ns` / `host.NewtonTXView` puts text in,
  types, makes it bold undoably and scrolls.
- ROM bugs kept, among them: `ReplaceAll` gives Format a wrong length after
  the last search; `GetCountPages` answers the view's own address when
  there are no pages; `OffsetToCaret` ignores its offset and uses the
  selection; `CheckBounds` swaps offsets but not their flags.

## 2026-09-29: the sound server, round 3 - coded sounds, recording, the Sound Recorder opens

- The codec channel: coded frames decoded by the `'codc` task a buffer at
  a time and scheduled on the output channel through the server's port;
  an IMA frame played with `PlaySoundSync` comes out exactly as
  `ExpandIMA` makes it (the round-2 coded-frame deviation gone).
- Recording: the server's input side (input channels, the input
  interrupt, `EmptyDMABuffer`), the compressor recording through a codec,
  the host driver's input with a test-signal microphone
  (`HostSoundSetSource`); a recorded-then-played round trip gives back all
  9600 samples, and IMA recording is exact against `CompressIMA`.  Bug of
  its own fixed: `protoSoundChannel`'s record direction is `'record`, not
  `'input`.  The Sound Recorder opens: open-apps reports 0 failed.
- `TSoundPowerHandler`; `TDTMFCodec` - an FM synthesiser, not a decoder: a
  score of up to 12 tones with envelopes, five algorithms, over the ROM's
  quarter-sine table (the "1" key: power at 697 and 1209 Hz, 2200 samples
  for its 100 ms envelope); `StopFrameSound`, now called before a package
  goes out of use (`DeActivatePackage`, `PackageUnavailable`; packages and
  stores link sound).
- Commits `5a7210a`, `ed5a2b1`, `5e00f2d`, `73b8ad5`, `5cb73d3`, `395649a`.

## 2026-09-29: frames - the last natives, and a NOT YET sweep

- The last three frames natives: `GetFrameStuff`, and the store frame's
  `CardSlot`/`CardType` over `GetStorePSSInfo` (`f438557`).
- The sweep of `src/frames/` (40 NOT YET comments to 20, all genuine):
  strings read and written through `TRichString` as the ROM does
  (`aref`/`setAref`, `StrMunger`, `GetChar`/`SetChar`,
  `StripDiacriticals`; comparisons collate by the sort tables, so
  `"a" < "B"` - `0196f25`); `vars.breakOnThrows`' break loop once per
  exception name, `&` keeping a rich string's ink, and `Stringer`'s
  trailer written in a byte order the host could not read back
  (`e83f0ab`); `TNSDebugAPI::Return` throws -48215 as the ROM's does
  (`17b623e`); `Uriah`/`UriahBinaryObjects`, the heap census (`64b9f97`);
  the stale reasons reworded and the GC's verbose report through the REP
  (`f5c8ffa`).
- Found on the way, for the sound agent: the importer compared class names
  with strcmp, so the ROM's reals of class 'Real (its own spelling) were
  never byte-swapped; now compared as symbols compare (`611feca`).

## 2026-09-29: the sound server, round 2 - sounds played from scripts

- The client `TUSoundChannel`, `TFrameSoundChannel` (`sound/FrameSoundChannel.h`),
  `GlobalSoundChannel` and the twelve `protoSoundChannel` natives:
  `PlaySoundSync` of the ROM click plays through the server - 260 samples
  reach the driver, 0.965 correlated with the click's own
  (`sound.PlaySound`, `host.NewtonSound`, `src/host/demo/sound.ns`).
  `newton` installs the host sound driver, a waveOut loudspeaker when
  windowed (`host/win32/HostAudio.cpp`, not yet heard) and the null
  backend headless; `NEWTON_TRACE_SOUND` says why a frame cannot be played.
  Found on the way: imported reals of class 'Real were never byte-swapped
  (the importer compared class names with strcmp; fixed with symcmp in
  `611feca`), which is what stopped `host.NewtonKeyHelp`.  Commits
  `1734952`, `e547245`, `81cb4dc`, `788e8a4`.

## 2026-09-29: the sound server, round 1

- The `PSoundDriver` seam (`sound/SoundDriver.h`, the ROM's driver
  protocol in its dispatch order); `TSoundServer` (`sound/SoundServer.h`),
  the `'sndm` app world with the output and decompressor channels and
  `FillDMABuffer` mixing (two 0xea0-byte buffers scheduled in turn); the
  host's `PMainSoundDriver` (`hal/host/HostSoundDriver.h`: 21600 Hz 16-bit,
  each buffer's end a host interrupt source - the new generic registry
  `hal/host/HostInterruptSources.h`, polled by `HostDeliverInterrupts` and
  folded into the idle task's wait, `docs/host-runtime.md` - and a null
  backend that captures what was played).  `test_SoundServer` plays
  16-bit blocks unchanged and 8-bit 11025 Hz blocks resampled.  Host bug
  fixed: an immediate command's value read at the wrong offset (`ULong` is
  pointer-sized).  Commits `f3b2f14`, `28ba50a`, `231091d`, `651a2bb`.

## 2026-09-29: the view natives finished - the key-help slip, a roll over a soup, ReFlow

Views are 95 of 95 natives bound.
- `354ede4`: the key-help slip (`views/KeyHelpSlip.cpp`:
  `FKeyHelpSlipSetup`, `FKeyHelpSlipDraw` and `GetCommandCharWidth`,
  `GetModifiersWidth`, `DrawModifierIcons`, `GetSlipWidth`);
  `src/host/demo/keyhelp.ns` photographs it over the Notepad
  (`host.NewtonKeyHelp`).  ROM quirks kept: the widest letter is carried
  from one column to the next, and a truncated name is drawn one
  character longer than fits.
- `c302bb3`: `TView::SyncScrollSoup` - a roll whose items are a soup
  cursor, stepped by the roll's height less `overlapScrollAmount` (else
  twice the `viewLineSpacing` inherited from the parents, which is what
  the first try of the demo measured); `src/host/demo/soupscroll.ns`
  (`host.NewtonSoupScroll`).
- `6579778`: `ReFlow` and `ReflowPreflight` with `ReflowText`,
  `SplitStyles`, the three style mungers, `SaveStylee`, the C
  `SetFontSize` and `TParagraphView::OffsetPastVisible` - the Notepad's
  print format laying a page out again for the printer
  (`views/Reflow.cpp`).  The decompiler dropped `ReflowText`'s text walk
  as unreachable; read from the assembly, it only ever stops at the end
  of the text, so a paragraph is poured whole and cut only where the page
  runs out.  ROM bugs kept: the styles of a piece not cut again, the 'all
  fonts and the ink print scale worked out after the styles slot was set,
  the room left reset to a whole page after every piece, `SplitStyles`'
  length for a part inside one run, a gutter test that is never true.
  `TestReflow`; `src/host/demo/reflow.ns` (`host.NewtonReflow`) walks the
  setup assistant, reflows a note into a page 160 wide and photographs
  the groups: a centred group of shapes shows the view lasso moving the
  group and not its children, which the ROM's Constructor does too.

## 2026-09-29: the rest of the view natives

- `e58914d`: `TView::SyncScroll` and its native (protoRoll's scrolling -
  the Preferences roll), `GrayShrink`, `FormatVertical`,
  `ExtractRangeAsRichString`, `ExtractRichStringFromParaSlots`,
  `ComputeParagraphHeight` (its box built through an unaligned load, read
  from the assembly), the picker's `GetScrollerValues`/`Scroll`,
  `KeyboardInput`, `DV`, `ViewAutopsy`.  ROM bugs kept: `FormatVertical`'s
  spread divides by `ChildrenHeight`'s count (one more than the children);
  `GrayShrink` offsets the view's global bounds a second time and resets a
  non-array `grayLevels` preference to nil.  New `test_ViewExtraNatives`.
- `86e36ad`: `DrawGraphic` over the `TSplashScreenInfo` protocol and
  `DrawSplashGraphic` (no implementation in this ROM: nil, and the script's
  own picture).
- natives.py (`6962519`) had filed a dozen view methods under frames;
  views are 91 of 95.  NOT YET, measured: the key-help slip
  (3.5 KB), `ReFlow` and its reflow group (about 7 KB, the print formats),
  `TView::SyncScrollSoup` (1.5 KB) - `docs/views/README.md`.
- Worked in parallel with the pictures, recognition and text agents in a
  build directory of its own (`tmp/build-views`); the other agents'
  in-progress edits to the shared tree broke the build twice (a `qd`
  function not yet declared, a recognition test) and were waited out.

## 2026-09-29: the recognition system's last gaps

- The seven unanswered methods (`024ee51`): the correction info's
  `GetAlternatives` (FGetAlternates), `Extract` (FExtractRange - its own
  walk, one comparison unsigned and the other signed, as the ROM) and
  `insert` (FInsertRange), `LookupCompletions` over
  `GetWordCompletions` (the prefix copied into 64 UniChars with no room
  for the terminator and only its first letter lowered, as the ROM;
  completions come back in the cursor's sorted order), `HandleUnit`,
  `HandleRawInk` and `VoteOnWordUnit` (the point at the middle of the
  unit's base-line box, clamped to its bounds - from the disassembly).
  `src/host/demo/alternatives.ns`, ctest `host.NewtonAlternatives`;
  `test_Dictionaries`' completions.  Recognition's natives: 125 of 125.
- The code gaps (`6a59f42`): `ValidateWord` asks the dictionaries and
  `WRecVerifyWordSymbols` (over the unnamed 0x00144470: Rosetta's domain
  when it reads, ParaGraph's `VerifyWordSymbols` otherwise);
  `FindBaseline` takes its first path over ParaGraph's `low_level` in its
  base-line-only mode - the decompiler read each of its three unaligned
  loads (the two heights, rc +0xec/+0xea, and the trace's count put in
  rc +0x96) as the halfword after the one the load takes; the arbiter's
  `ArbitrateGraphicsWords`, `ArbitrateByRules`, `GetGraphicBiasedScore`,
  `GetFirstWordIndex` and the shape half of `ArbitrateEarly`;
  `TWRecognizer::EndInkStrokeGroup`.  The engine's own VM heap is decided
  against (nothing on the host depends on it).
- Host test note: `test_Words` now makes the dictionaries (and a stand-in
  `rcbuildchains`) before validating, the ROM never running without them;
  `WRecVerifyWordSymbols` answers "nothing to object to" with no
  recognition system (DEVIATION, host tests only).

## 2026-09-29: the text engine, round 1 - towards protoTXView

- Sized the path to the 39 protoTXView methods natives.py now files
  under `text`: 292 functions not done, about 45 KB (`callgraph.py`, a
  lower bound); the plan by class and layer is `docs/text/README.md`'s
  "Not yet reconstructed - the plan".
- `text/TXOffset.h`: `TXOffsetPos` (the ROM's two-word TXOffset, for
  where it is passed by address) and `TXOffsetRange` (CheckBounds' quirk
  kept: the offsets swap, the flags do not).
- `text/TXRun.h`: `TXRun`, its virtuals in the ROM's slot order (the pure
  ones named from TXGraphicsRun's vtable), and `TXRunRange`
  (`CharToTextRun`: the text run an offset takes its style from).
- `text/TXRulerRange.h`: the ruler ranges with the pending ruler of the
  paragraph not yet typed, ValidateRuler/ValidateRulerRange (the
  discarded recursive answer kept), CharRangeToParagRange,
  GetReplaceExtraChars, and `TXGetParagStartOffset`/`EndOffset`
  (SearchChar's 0x0c means any line break).
- `text/TXUtilities.h`: long rectangles (IsPointInside counts both edges,
  kept), the scratch region pool, TXClipFurther/TXCalcClipRect/
  TXInvalSectRect (the root view's vtable +0x54 is `Dirty`, found with
  `vtable.py --find ClassID__9TRootViewCFv --slot 0`),
  TXGetNewDefaultObject.  `text` now links `qd` and `views`.  NOT YET:
  TXScrollRect (QuickDraw's ScrollRect).
- `text/TXLinesHeights.h`: the lines' heights as groups of equal lines,
  PixelToLine (it gives back the found line's top), TXFormatReflowLines,
  TXParagCtrlChars.
- Tests: `test_TXRunRange`, `test_TXUtilities`, `test_TXLinesHeights`.
  Built in `tmp/build-text` (in parallel with other agents); ctest there
  130/130, open-apps only the Sound Recorder.

## 2026-09-29: pictures round 3 - MakePict, the credits, word breaks

- `MakePict` (`64a793c`): `FMakePict`, `CommonMakePict`,
  `ROM_CommonMakePict`, `SetStandAloneBoundsInViewsRecursively`, and
  `MakeShape` of a view.  The About slip (magic pointer 152) opens its
  credits view for an application with `aboutInfo.credits`, which makes
  the lines one picture with `MakePict`; no application in the ROM has
  credits, so `src/host/demo/credits.ns` supplies one.  On the way:
  `DrawPicture(RefArg...)` had no shape branch (a picture shape given to
  `CopyBits` drew nothing), `DrawShape`'s offset workaround went, and the
  ROM's `ForceScaling` brackets were added to `HitShape`, `PointInShape`,
  `DrawIntoBitmap` and `MakeRegion`.
- `FindWordBreaks` (`ef99232`) runs the locale's break table (a Script
  Manager table: a class table and two state machines) instead of
  breaking at spaces; `DoTextOnce`'s option selectors 9 and 10.
- A width to fit is measured with a stretched strike's scaled advances,
  as the ROM measures it (`test_Views`' espy-18 paragraph updated).

## 2026-09-29: pictures round 3 - TQDScaler and text at a scale

- `TQDScaler` (`d0d51bb`, `qd/Transform.h`): the scaler takes the port's
  procs over while a transform is in force, and its eleven procs map
  what they are given through the transform the stack comes to
  (`RecalcTransform`); the frame pen is scaled (its height from its
  width - ROM bug kept) and the port's clip, set in the drawing's own
  coordinates, mapped and cut by the clip outside.  `SetStdProcs` now
  fills all fourteen procs, which the scaler starts from for a port with
  none.  `TQDScaler::Offset` answers nothing now, so `views/DrawShape.cpp`'s
  offset DEVIATION is a no-op awaiting removal.
- Text at a scale: `DrText` opens the fonts at the size times the scale
  and stretches the nearest strike when there is none of that size
  (espy 12 at 2.0 is the 16-point strike at 1.5).  Found on the way:
  espy 24 at 1.0 is not the same pixels as espy 12 at 2.0 - the ROM's
  ratios come out 1.49998 and 1.5.  NOT YET: the ROM fits a width with the
  stretched advances; the host keeps the strike's, which the paragraphs'
  line breaks (and `test_Views`' espy-18 style runs) depend on.
- `src/host/demo/scaledmap.ns` (ctest `host.ScaledMapDemo`): the World
  Clock's map at half size, and shapes with text doubled and stretched.
- Ink words and italic in the recorded scenes (`2737dc6`): `test_Ink`
  records text whose runs are ink words and plays it back to the same
  pixels, and pins the ROM bug that one ink-word style alone plays back
  as nothing.  Host bug found on the way: `GlyphInkData` read an ink word
  held as a block (a rich string's, or a picture's 0x81a4) two bytes
  short - the size halfword counts the word, not itself - cutting its
  strokes.

## 2026-09-29: pictures round 2 - curves, paths, pixel patterns, arcs, italic

- Curves and paths (`3f1d0f8`, `qd/Curves.h`, `qd/Paths.h`): the verbs,
  `StdCurve`/`StdPaths` recording and drawing, `FrCurve`'s five halvings,
  the TrueType path walker, and `ParsePicCodes` mapping and drawing both.
  ROM bugs kept: a curve is mapped twice on playback; a "same curve" is
  recorded as 0x0c88+verb, which playback reads as a reserved opcode;
  `GetCurveBounds` never lets its first point reach the maximum.  The
  DDK's path words became `Long32` (sync patch).
- Pixel patterns of type 1 (`a2f0ceb`, `qd/PixelConvert.h`):
  `GetPicPixPat` reads them whole and `ConvertPixPat` makes them the
  screen's kind through the row converters.  ROM bugs kept:
  `ConvertIndex8to4`'s first pixel takes its gray's low nibble; rows not
  a multiple of four bytes are laid out skewed.  A recorded four-bit
  pattern comes back a shade out for some grays - the ROM's own round
  trip through `PutColorTable`'s ramp and `RGBtoGray`.
- Arcs of less than a full turn (`fd38560`): `DrawArc`'s row loop, each
  row cut by the lines at the two angles.
- Italic (`cdfd8c8`): each glyph row moved right as `DrTextChunk` shears
  its slab, from a slab bottom that lies below the descent by the descent
  again - so the baseline row itself moves.  The open-apps smoke still
  opens everything but the Sound Recorder, and the World Clock's map
  still draws.

## 2026-09-29: pictures round 1 - recording, and text in pictures

- Pictures recorded (`3ef412d`, `qd/PicRecord.h`): `OpenPicture`,
  `ClosePicture`, `KillPicture`, `CheckPic`, the `PutPic*` family,
  `StdPutPic`, `PackBits`, `EqualPat`, and the recording branches of
  `StdRect`, `StdRRect`, `StdOval`, `StdArc`, `StdLine`, `StdPoly`,
  `StdRgn`, `StdBits`, `StdComment`.  A scene of every standard proc,
  recorded and played back, gives the same pixels as drawn directly.
  `analysis/pictures.py` walks the ROM's own 30 pictures: they use only
  bitmaps, clips, comments, pen size and short lines, so text, curves
  and paths only reach a picture by being recorded.
- Text in pictures (`be66d0e`, `qd/TextObject.h`): text objects
  (`NewText`, `DisposeText`, `DrawTextObj`, `CallDrawText`, `StdText`)
  so that `DrawTextOnce` draws through the port's text proc, as the ROM
  does; `DoPutText` records both the Newton's text (0x81a0-0x81a4) and
  the Macintosh's (LongText); `DrawPicText`/`TextCleanup` and the
  0x28-0x2b branch play it, `PicPlay` now keeping the ROM's text state.
  ROM bugs kept: 0x81a0 never remembered; LongText's byte count; a single
  style's carried family never filled in on playback.  A ROM bug not
  kept: `TextCleanup` gives back blocks inside another (host heap).  A
  correction on the way: `kPicDefaultTextOptions`' 1 is the transfer
  mode (srcOr), not the last word.

## 2026-09-29: packages round 6 - segments, the progress callback, compressed large objects; packages closed

- `store:RestoreSegmentedPackage(soup, keys)` over `CPackageArchivalPipe`
  (`packages/PackageArchivalPipe.h`, `10c38f9`): a buffer pipe over a soup
  of chunk entries (each 4K a `PackageEntry` binary, the entries' unique
  ids the keys).  Host bug found on the way: `CBufferPipe::ResetRead` left
  out the ROM's `Seek(0, end)`, so a fresh read buffer looked full of
  whatever its block held and the first read returned it;
  `test_Pipes` had asserted the old behaviour.  The end-to-end test had to
  go into a booted demo (ctest `host.NewtonSegmented`): the ROM's own
  `RegisterNewPackage` wants the booted machine's globals, and it refuses
  a package whose name the store already has, so the demo takes Formulas2
  off the store before restoring it from its chunks.
- The progress callback, `TLOCallback` (`stores/LargeObjects.h`,
  `4663bea`): a record, not a class - the function to call, the script's
  function and info frame, the frequency - made by `AllocatePackage` and
  told by `TPackageIterator::Store` as a package streams in.  The first
  call only makes the info frame.
- `LODefCreateFromComp`/`FillChunkArrayCompressed` (`56bb4ce`): a large
  object made again from `LODefaultBackup`'s compressed stream, so a VBO
  through NSOF written with `SetCompressLargeBinaries` reads back.
- XIP packages measured and recorded, not started: about 11 KB at
  0x00277d54-0x0027aa00, standing on the ROM domain manager's page
  faulting.
- Packages closed: `docs/packages/README.md` has a Status table of what
  is left and what each waits on; `docs/next-steps.md`'s plan moved into
  this log (below).  31 of 32 package natives answered.
- ctest 125/125; coverage 12453 citations, 0 bad, 7251 of 16671 (43.49%);
  natives 1041 of 1326 (78.5%); open-apps: only the Sound Recorder fails.

## 2026-09-29: packages round 5 - 1.x packages, TPixelMapCompander, SuckPackageOffDeskTop

- **The 1.x packages** (`c3bf661`; `StorePackageNatives.cpp`): the
  store's 1.x package directory (a System soup entry listing pssids) and
  `Activate1.XPackage`, `DeActivate1.XPackage`, `Remove1.XPackage`,
  `store:1.XPackageToVBO`, the uncalled `StorePackages*Available`, and the
  1.x `NewPackage` (RestorePatchFromPipe's).  ROM quirk kept:
  `Activate1.XPackage` answers the id or the error as one integer.  ctest
  `host.NewtonOneX` (`src/host/demo/onex.ns`).
- **TPixelMapCompander** (`e8c2e7d`; `stores/PixelMapCompander.cpp`): a
  store bitmap's default compander - LZ over row-delta filtered pages,
  the row length from a 0x2c-byte header the first write keeps; registered
  by `InitQDCompression` from `InitGraf`.  The host's domain manager now
  passes the object's base as a page's last argument (as the ROM's does)
  and writes pages from a copy (DEVIATION: the ROM writes a page out as it
  lets it go, and this compander filters the page in place).  ROM bug
  found: `FillChunkArray` passes nought as the base, so a bitmap filled
  from a pipe reads its PixelMap from the vectors page.  `MakeBitmap`'s
  store bitmaps need no compander named now (`host.NewtonVBO`).
- **SuckPackageOffDeskTop** (`857813b`) over `utility/StdioPipe.h`'s
  `CStdioPipe` - the C library's stdio, the desktop's files on the
  MessagePad and the host's own here (DEVIATION); ROM quirk kept: a read
  past the end sets the count and eof and still throws -3.
- The heapcheck failure of round 4 is the entry below.

## 2026-09-29: a system call's answer lost to a switch at its exit

- The boot's store packages failed to activate whenever `NEWTON_HEAPCHECK`
  was set, even at a count that never walks.  The hooks change nothing in
  the heap; they only slow the host (every `DisposPtr` walks it).  The
  failing call was `InstallPackage`'s RPC to port **0**: `PackageManagerPortId`'s
  name server lookup had gone to port 0, because `TUNameServer`'s
  `GetPortSWI(kGetNameServerPort)` had answered 0.
- Root cause, in the host runtime (`os600/user/host/SWI.cpp`'s
  `ExitWithResult`, and `GenericSWIStub.cpp`): a glue's result was only
  returned, and when `HostSWIExit` switched the task out (a timer or the
  time slice falling due at the exit - which a slow host makes likely) the
  stub answered the saved r0 instead - whatever r0 held at the call.  The
  ROM's exit path saves the switched-out task's registers with r0 still
  holding the glue's answer.  Fixed: the result is stored in the saved r0
  before the exit, so a pre-empted call keeps it and a later completion
  still overwrites it (`docs/host-runtime.md`).
- Any system call could have been hit on a slow run; this is the likely
  cause of other rare "impossible" failures seen under load.  ctest
  `host.NewtonPackageStoreSlow` (the store-package boot under
  `NEWTON_HEAPCHECK=100000`) fails without the fix and passes with it;
  `NEWTON_HEAPCHECK=1` and `=20` runs activate the package too.

## 2026-09-29: packages round 4 - packages on a store

- **The store side** (`135a556`; `stores/PackageObjects.cpp`):
  `DeallocatePackage`/`RemoveIndexTable`, `PackageAvailable`/
  `PackageUnavailable`, `DeletePackage`, `IdToStore`/`IdToVAddr`/
  `StoreToId`, the `TLrgObjStore` and `TStoreDecompressor` protocols,
  `GetLOAllocator`; `InstallPackage` tells the domain manager a store
  package's id.  Found on the way: `LODefaultDelete` is a branch to
  `DeallocatePackage`, not the no-op it was first read as.
- **Writing and reading** (`338308e`; `packages/StorePackages.h`): the C
  and frame relocation generators, `TStorePackageWriter`,
  `TPackageIterator::Store`, the six store decompressors,
  `TStoreCompanderWrapper`, `TLOPackageStore`, `AllocatePackage`/
  `NewPackage`, `BackupPackage`.  Host bug found: the domain manager read
  a 0x20-byte large-object root from a package's 0x14-byte one.  A test
  run after `TestStreamed` crashes in the 'pipe' world that test leaves
  waiting, so `TestOnStore` runs before it.
- **The NewtonScript side and the boot** (`d15dea5`;
  `packages/StorePackageNatives.cpp`): `SuckPackageFromBinary`,
  `RestorePackage`, `ActivatePackage`/`DeActivatePackage`, `ObjectPid`,
  `ObjectPkgRef`, `PidToPkgRef`, `PssidToPkgRef`, `PssidToPid`,
  `GetPkgRefInfo`, `GetPkgInfoFromPssid`, `PidToPackageLite`,
  `IsProtocolPartInUse`, `IsPackage`, `GetPackages`' store slots, the
  imports' `client`; `PreMain` activates the internal store's packages
  (`FPenPos` over `PollTablet`, which `ActivateStorePackages` asks);
  `newton --package` stores the package, so with `--store` it survives a
  restart (ctest `host.NewtonPackageStore`).  A package's name is
  big-endian UniChars on every host: `GetPkgRefInfo` converts it (the
  first version answered "").

## 2026-09-29: packages round 3 - the large binaries

- **Large binaries (VBOs)** (`2735709`; `stores/LargeBinaries.h`,
  `stores/Ephemerals.h`): `LBData` and its eight indirect-binary procs,
  `AllocateLargeBinary`, `WrapLargeObject`, the entry cache `gLBCache`,
  `Load`/`Duplicate`/`DeleteLargeBinary`, commit and abort through the
  store wrapper's `TEphemeralTracker`, the store object format's tag 12,
  NSOF's large binaries (and `LOWrite`, `LOSizeOfStream`,
  `LODefaultBackup`, `LODefaultStreamSize`, `DuplicatePackageData` under
  them), and the natives (`NewVBO`, `NewCompressedVBO`, `IsVBO`,
  `GetVBOStore`, `GetVBOCompander`, `GetVBOCompanderData`,
  `GetVBOStoredSize`, `ClearVBOCache`, `VBOUndoChanges`).  `THostStore`
  answers "LOBJ".  Host bugs found: `TStoreWrapper::Dirty` and
  `SparklingClean` did not return early as the ROM's do (Dirty now locks
  the store, SparklingClean flushes the ephemerals).  The test's one
  surprise was its own: an `LBData*` kept across an allocation is stale
  once the heap compacts.  `test_LargeBinaries`.
- **The consumers** (`01ec11f`): `GetBitmapInfo`, `MakeBitmap`'s store
  option, `GetLearningData`'s VBO, `IsValid` of a large binary.  The
  booted host never registered the store companders (the ROM does it in
  `RegisterROMDomainManager`, NOT YET) - `HostMountStores` does now.
  ctest `host.NewtonVBO`.
- **An older store file still opens.**  A store written by the build
  before `a93d860` (`newton --store`, walked through the Setup
  assistant) boots on the new build with its user and fourteen soups, a
  VBO can be added to it (the `'ephemerals` list is made on first use)
  and is read back on the next boot.  `a93d860` changed only the
  companders' words, and no host store held compander data before the
  large objects - so nothing on an older file is read differently.

## 2026-09-29: packages round 2 - streamed sources and large objects

- **Streamed package sources** (`5b665c9`; `packages/PackageLoader.h`,
  `PartPipe.h`): `TPackageLoader` and `cPackageLoad`, the `'pipe'` world
  (`TPipeApp`, `TPipeEventHandler`, `TPipeEvent`), `CPartPipe`, and the
  manager's stream branches in `BeginLoadPackage`, `LoadNextPart`,
  `LoadProtocolCode` and `TPartHandler::Copy`.  A streamed frames part is
  one NSOF object.  `test_PackageManager`'s `TestStreamed`.
- **The store companders read big-endian** (`a93d860`): a root's
  chunk-table id and the table's block ids were read as native words.
- **Large objects** (`6b06f94`; `stores/LargeObjects.h`,
  `stores/host/HostLargeObjects.cpp`): the large-object layer over a host
  ROM domain manager that keeps each mapped object whole
  (DEVIATION).  `test_LargeObjects`.  The large binaries on top of it
  (`LBData` and the rest) are round 3.

## 2026-09-29: the 'dict and 'comm part handlers

- **`TDictPartHandler`** (`recognition/DictPartHandler.h`, 0x0008fa44,
  0x0008fd5c-0x00090284): a 'dict part's dictionaryList copied into the
  heap and registered with `AddDictionary`, the ids kept, and disposed of
  again on removal (`FDisposeDictionary`); `Expand` for a streamed part.
  DEVIATION: the part imported into a host area first (the frame part
  handler's import, now `ImportPackagePart`) and kept until removal.
- **`TCommPartHandler`** (`packages/FramePartHandler.h`, 0x0013a5d8,
  0x0013a760): an 'auto part whose configurations are registered with
  `RegCommConfigArray`.  ROM bugs kept: the 'auto installation's answer is
  dropped, and `RemoveFrame` looks for the configurations in the remove
  object, which never has them, so they are never unregistered.
- The newt world registers both in the ROM's order (`'form`, `'dict`,
  `'auto`, `'comm`; `'book` NOT YET).  `recognition` now links `packages`.
  `test_Dictionaries` and `test_Units` test them at the function level.

## 2026-09-29: packages - the plan, and units

- **The plan for finishing packages**, sized with `callgraph.py`, in
  `docs/next-steps.md` ("Now: finishing packages"): units, the `'dict`
  and `'comm` handlers, streamed sources, then large binaries on a store
  (which packages on a store, 1.x packages and most of the remaining
  package natives stand on), the `'book` handler over the book reader,
  and protocol parts (recorded, not portable).
- **Units** (`packages/Units.h`, 0x000cf868-0x000d1038): the export and
  import tables (`InstallExportTables`/`RemoveExportTables`,
  `InstallImportTable`/`RemoveImportTable`, `InitMPTableRegistry`, the
  comparers), the pending imports (`PkgPendingImport`/`RExPendingImport`,
  `RegisterPendingImport` x2, `FulfillPendingImports`,
  `RemovePendingImports`), `ResolveImportRef` - an import ref is a magic
  pointer of table 2 + the unit's slot - `AllocateExportTable`/
  `FreeExportTable`, `InitRExMagicPointerTables` (now run by
  `InitMagicPointerTables` through a hook: frames sits below packages),
  and the natives `CurrentExports`, `CurrentImports`, `PendingImports`,
  `FlushImports`, `GetExportTableClients`, `FulfillImportTable`, plus the
  trivial `BackupPatchPackage`/`RestorePatchPackage`.  The frame part
  handler installs and removes them; the boot's "units are not
  installed" line is gone and the ROM's five exporting parts register
  seven units.  `CSortedList::Insert` answers its error, as the ROM's does.
- DEVIATION: with no ROM domain, a part's import refs are resolved over
  its imported host area (`RelocateImportRefs`, the import-ref half of
  `RelocateFramesInPage`, reading the untouched words from the package's
  bytes - `TImportedObjectArea` now keeps them, `fBytes`), and
  `FlushPackageCache` relocates that area again.
- ROM bugs kept: `RegisterPendingImport`'s allocation test looks at the
  wrong pointer; `InstallImportTable` throws out-of-memory for a part
  installed twice; the removed export and import items are never freed;
  a part whose `InstallFrame` fails keeps its exports.
- **Host bug found**: `RemoveFramesPart` gives the area's memory back,
  and the next part imported can be given the same addresses, so the
  find-offset cache answered a new frame's slots from a freed map (the
  exporter's `_ExportTable` came back as its `_ImportTable`).  It now
  clears the cache.  `test_Units` builds an exporting and an importing
  part in the MessagePad's layout and installs and removes them in both
  orders; ctest `host.NewtonUnits` lists the ROM's units.

## 2026-09-28: the recognition system's last pieces - status complete

- **The orthographic learning** (`recognition/Ortho.h`, `Ortho.cpp`,
  `OrthoDB.cpp`, `OrthoTables.cpp` from romtable.py's `_2C16`; commit
  c7d5594): `ORCreateLearnInfo` records which stretches of the trace
  made each letter of a word read (the big-endian learn array, 'ORTL' in
  the training data), and `ORTraining` - from `XRWDoLearning` - trains the
  letters of the word the writer settled on into the 0x6000-byte
  letter-shape database (`TrainTrajectory`: the trace normalised,
  resampled at sixteen points, `FDCT16` each way, fourteen bytes kept;
  `SearchInDataBase`, `Occam`, `AddToDataBase`).  ROM bug kept: `Occam`
  reads an empty answer list's first entry.  DEVIATION: `SDiv` by nought
  answers nought; the learn array's cached parts pointer is left nought.
  (Beware `Repar`: its loop is a do-while the ROM runs fourteen times for
  sixteen points - a for loop comes out one short.)  `cursive.ns` turns
  `bigLearningEnabled` on, and a live run makes a 21-entry learn array and
  trains three classes (ctest `host.NewtonCursive` checks the trace);
  `test_Ortho`.
- **`AL_NextSet`** (Airus selector 8 for lexicons, with `AL_NextSetCB`;
  commit 4c43df9): what may follow a node as one string, each character
  once.  `test_Airus`.
- **`TEditView::TrackDistort`** over the polygon selection (commit
  915145e): `TPolygonHilite` (the selection's own copy of its points,
  `MakeHilite`/`MakeInkHilite`/`HiliteAll`, `ClickOptions` 1/+2/+4,
  `Encloses` over `LineHitRatio`, the two-pass `DrawHilites`,
  `DeleteHilited`, `AddHilited`, `UpdateBounds`, `SetPenSize`), commands
  0x43 (a point moved) and 0x4b (the pen size), and
  `TDataView::DrawHilitedData`.  A corner pressed in `HiliteClick` dices
  the shape into a copy, drags the corner and sends 0x43 when the pen
  lifts.  Host bug fixed: `TView::LocalOrigin` took the view's own
  contents origin where the ROM takes the parent's (a partly selected
  paragraph was diced to the wrong place).  `test_Views`' `TestDistort`.
  NOT YET: `HiliteTraced` (a traced part of a shape, ~7.5 KB), and with
  it the partial `RemovePoints` and command 0x44.
- **`RotTiledBitmap`** recorded rather than reconstructed (commit
  7b38433): `Tilable`'s sizes are fax pages (216-byte rows by 1146, 2292,
  1152 or 2304), not the screen as the comments had it; the tile turn
  works on a large binary on a store with its compander, and the host
  has neither large binaries nor a fax receiver.
- **The French/German accent checks** (`CheckDiacriticsDirections`,
  `AnalyseDiacriticsDirection`, about 3.2 KB) left: only a French or
  German letter set asks for them.
- `docs/recognition/README.md` now opens with the system's status and
  the short list of what is left and why.

## 2026-09-28: a field's base line and grid reach the cursive engine

- `TWordRecognizer::ConfigFromFrame` (0x00167158) split out of
  `ConfigureArea` as the ROM has it, now handing the 'STXR' domain a
  configuration's `rcBaseInfo` (`FromObject` 0x00035830, `GetWordGeom`
  0x001686ec over `gTabScale.y`) and `rcGridInfo` (`FromObject`
  0x0003598c, `GetGridGeom` 0x00167010).  ROM bug kept: the heights and
  spacings keep only their low byte.
- Host bug fixed: the STXR domain's selectors 0x2000b/0x2000c and
  0x2000d/0x2000e copied the wrong way round (the ROM's memcpy takes the
  destination first; b and d answer, c and e set).  Tests:
  `test_WordDescriptors`' `TestGeometry`, `test_RecConfig`'s FromObject.

## 2026-09-28: the digit reader's merge - written numbers read

- `recognition/ChunkMerge.cpp`: `ChunkPatchXrdata`, `ChunkSortAnswers`
  (over the unnamed sort 0x002a4c04 and the letter boxes 0x002a4a34) and
  `ChunkCorrectByLexDB` (the lexical-database walk with its confusable
  characters and backtracking stack, 0x002a5414-0x002a55bc and
  0x002a7078-0x002a7168; the date check over `kChunkMonthDays`,
  romtable.py 0x0037ae10; the x rule), all from the disassembly.
  `GCTryToRecognize` now calls `ChunkProcessor`; `FillRecwordSplitInfo`'s
  number branch (0x0019e9e8) is real.  `src/host/demo/numbers.ns`: "42",
  "10", "217" written with the cursive letter set, the page reads "42 10
  217" and "217" is offered as "2/7" (ctest `host.NewtonNumbers`).
- `TParagraphView::HandleWord` divided by an empty word's length, which
  trapped on the host; the ROM's `__rt_udiv` throws evt.ex.div0
  (0x0038cb54), so the host now throws too.  The empty word came from the
  cursive reader before the merge existed; nothing produces one now.
- `packages.PackageIterator`'s intermittent failure was its test: the
  ROM's `TPackageIterator` never looks at a pipe's eof, so a package cut
  short is verified out of uninitialised memory (ROM bug, commented); the
  case is now a deterministic bad-processor directory.

## 2026-09-28: SearchDigit_S, Digits whole, CutNumberInDigits, ChunkProcessor

- **`SearchDigit_S`** (`recognition/ChunkSearchS.cpp`, 0x00290ed8, 45
  unnamed statics, all from the disassembly): the arcs pass, chunk by
  chunk (@, brackets, 9, the bars - 5 and crossed 7 with a bar, +, minus -
  and 3), the small marks (dot, comma, solidus), and the passes that
  settle the marks kept for later (stacked marks: 8, per cent, colon;
  bars; rings; dots).  `TestSearchS` draws each and checks what is read;
  `TestFindPound` now takes its bar from S.  The 7 with a bar is the
  crossed 7: a bar at the top of the stem is refused (the stem's foot
  must be 20-70% below the bar's end) and read as a minus.
- **`Digits`** (0x0029c94c) with all its statics and
  **`CutNumberInDigits`** (0x002a75b0) (`recognition/ChunkDigitsMain.cpp`):
  the doubtful digits taken out (which is what writes a 0 V and S both
  read out once - running S in the number test before these were done
  wrote "100"), the cells, the verdicts (area code in brackets, lone #,
  lone digit written its usual way, SearchNumber), the tagNumBoxes, the
  runs of other strokes, and the words taken for numbers ("is", "good").
  `TestDigits`.
- **`ChunkProcessor`** (0x002a6b50, `recognition/Chunk.cpp`), tested
  directly (`TestProcessor`) and **not yet called**: wired in, "42" and
  "10" written on the Notepad with the cursive letter set were found as
  numbers, but the narrowed configuration leaves the low level no xrs
  and the merge that makes the readings (`ChunkPatchXrdata`,
  `ChunkSortAnswers`, `ChunkCorrectByLexDB`) is NOT YET, so the empty
  word crashed `TParagraphView::HandleWord` (a divide by the word's
  length).  The call stays out until the merge is in.
- ROM quirks kept, the notable ones: `HWRAbs(0)` again (S's span tests),
  a pair of bounds no positive span meets (S's 9 tail), a subclass
  compared with a chunk kind (the three-chunk @), the bracket counter
  reading the stack entry after the one it filled (DEVIATION: nought).


## 2026-09-28: the digit reader's chunk searcher, SearchNumber and FindPound

- **`New_SearchDigit_V`** (`recognition/ChunkSearchV.cpp`, 0x00296e04 and
  its thirteen unnamed statics, the five named ones at 0x0028eb9c-
  0x0028fa14, `ComposeTrace`): each chunk asked by its class what it
  starts - 1, 7, H, 2 from a line; 8, 1, 7, 9, 2 from a curve down; 0, 6,
  9, 5, 7, 2, 8 from arcs and circles; 2, 5, 3 from an S; 3 from three
  brackets; #, <, > and the other sign codes.  All from the disassembly.
  ROM bugs kept: the horseshoe's bar read from the chunk `first` places
  on; a direction taken from (x, x); a tail compared with half a circle's
  width; a height from node `fKind`.  DEVIATION: a nil chunk's fields read
  as nought (the ROM reads low memory).
- **`SearchNumber`** (`recognition/ChunkNumber.cpp`, 0x002a28d0 and
  twelve statics): the statistics over the digits the second looks wrote
  out and the verdict over them.  ROM quirks kept: the too-wide mark is
  overwritten at once by a milder one; the deleted-skipping walk answers
  a deleted object at a list's end; the sign check with no stroke to
  compare answers the caller's register.
- **`FindPound`** (`recognition/ChunkPound.cpp`): a bar and the stroke
  before it as a pound sign.  ROM bug kept: directions wrapped by 23.
- `test_Chunk`: `TestSearchV` (a drawn 1, 0, 2, 3, 6, 7, 9, #, <, >),
  `TestSearchNumber` (L, K, V and the second looks run as `Digits` runs
  them: 42, 10, 217 and 11 numbers, a lone 2 and stepped 1s not),
  `TestFindPound` (a drawn pound sign found - its base must be wavy: the
  ROM wants the foot below the base's crest).
- ctest 112/112; coverage 11939 citations, 0 bad; 6852 of 16671 functions
  (41.10%).

## 2026-09-28: the digit reader's second looks and SearchDigit_K

- **The second-look pass** (`recognition/ChunkSecondLook.cpp`, ROM
  0x0029ce20, the twelve statics it runs and the variant test
  0x002a01dc): the digits found sorted left to right, corrected by their
  neighbours (commas, full stops, solidi, brackets, guillemets, B and D,
  the bars of other strokes, digits the unused strokes beside them rule
  out, variants the field does not allow), then ThreeToFive and
  RecognizeZCCW, the digits and gaps written out as class 1900.  All from
  the disassembly - the decompiler lost the two stack arrays the pass
  keeps its digits in and the argument order of the twelve.
- **`SearchDigit_K`** (`recognition/ChunkSearchK.cpp`, 0x00289604-
  0x0028d9d0, twenty functions, and `find_direct_forward`/`_backward`):
  #, x, the 4 in three ways, 7, %, 8.  The statics' names are ours (the
  ROM has none): what each one recognises was read out of its tests.
- ROM quirks kept: the solidus test ends the whole second-look pass at a
  lone "1"; the last digit is never counted among the 2s; the ring test's
  "chunk before" is the first arc; the arcs' flatness loop reads one
  bracket; the 4 of value 44 is never made; nothing bounds the gaps the
  pass keeps (DEVIATION: the host stops at the end of the ROM's block).
- `test_Chunk`: `TestSecondLookPass` (order, gaps, seven corrections) and
  `TestSearchK` (a 4, x, 7, #, 8, % drawn and found; a 7 is found only
  with its bar 17..20 steps against its stem, as a hand writes it).
- ctest 112/112; coverage 11904 citations, 0 bad.

## 2026-09-28: the digit reader's first searcher

- `Digits`' top level read; done under it (all from the disassembly,
  `recognition/ChunkDigits.cpp`, `ChunkSearchL.cpp`): the writing's line
  (`DefHeightsForNumber` - each chunk's ends placed 60/45/30 in bytes at
  +0x44/+0x50 of what had looked like two words), the circles
  (`GetCircles`), `SearchDigit_L` and its seventeen statics (a $, a 2 or
  7, a 5 with its bar, a 4 or 9, a 3, 5 or 9), the geometry the
  searchers share, and the second looks `ThreeToFive`, `RecognizeZCCW`
  and `Check_4`.  A digit found is a class-1300 object, value 1400 + the
  digit.
- ROM bugs kept: `HWRAbs(0)` in the box joiner (no boxes are ever
  joined); the 4 test that asks a direction and throws the answer away;
  the $ test that compares a boolean with an eighth of the height;
  `ThreeToFive` not forgetting its turns between digits.
- The decompiler dropped arguments to several divisions (`__rt_sdiv(6)`),
  read `__rt_sdiv`'s quotient as its remainder once more, and lost
  `HWRAbs`'s argument; every function here was read from the assembly.
- `test_Chunk`: a 0 has one circle; a 5 with a separate bar, a 5 in one
  stroke and a $ are found; an unlifted 5 is turned from 3 to 5; a 4 laid
  over another digit is taken out.

## 2026-09-28: the digit reader's chunks

- The cursive reader's digit reader, steps (1) and (2) of its plan and
  the start of (3): the trace's turns (`ExtrWordTrace_V`) and polyline
  (`GetLineApprox`, `SetAllDirections`) in `recognition/ChunkTrace.cpp`;
  the list of low objects (`LO_*`) in `ChunkLowObj.cpp`; `ChunkConstruct`
  and everything under it - chunks, strokes, brackets, the chunk classes,
  the unnamed reclassing pass (from the disassembly) - plus
  `ChunkPutClassesToLO` and `DefRectForChunks` in `ChunkConstruct.cpp`.
  `tag_WORD_TRACE`'s +4 is a word of flags (it had been two shorts);
  `tag_wapx_type`, `tag_CHUNK`, `brack_type`, `tag_STK` keep the ROM's
  layouts, `LOBlock` and `tag_CHUNK_STAFF` are host layouts (pointers).
  ROM quirks and bugs kept: the "median" height one past the middle, a
  dead order check, a split clearing the wrong node's first flag,
  `LO_Add` losing the class worked in when full, `LO_GetRealChunkInd`'s
  group count, `DefRectForChunks` writing four words through a `_RECT`
  (the low level's `_RECT` is four halfwords: two types of one name).
  The ROM's `memcpy` copies top-down only when the source is below, so
  the brackets' removal is a `memmove`.  `test_Chunk` (new) draws a 4
  and a 2.  Found: `SearchDigit_L` is not small - it calls seven statics
  inside `RecognizeZCCW`'s and `DgtFromDnHorseshoe`'s extents, and reads
  staff +0x40, which `Digits` sets - so step (3) starts at `Digits`.

## 2026-09-28: the cursive reader's leftovers; the digit reader begun

- `SetStrXrRC`: a recognition configuration's `strxrCommands` carried out
  on the strokes-to-xrs block (byte commands reach the host's own fields
  by their ROM offsets; ROM quirk kept: commands 0x45 and 0x46 both name
  +0x54).
- The readings of a graph of alternatives (a fixed-string field's):
  `MakeRecWordsFromGraph`, `MakeNewPath`, `FillRecWordsElement`,
  `MergeTwoRecWordsSets`, and `EvaluateAnswers`' two passes (a number's
  readings and a word's) merged - all from the disassembly; ROM bug kept:
  a letter read as another clears the reading's first variant.
- Learning: `TWordRecognizer::DoLearning` hands the pen's trace
  (`GetTraceFromStrokes`, there all along - the NOT YET named a wrong
  address) to the word domain; host bug fixed: `UnitID` read a host ULong
  out of a unit id written as two UniChars, so `DoIndexedLearning` found
  no recogniser and crashed.  `cursive.ns` now learns "ton" and the
  letter weights move (ctest `host.NewtonCursive`).
- The digit reader sized (102 functions, 150 KB) and planned
  (`docs/next-steps.md`), and begun: its context and the configuration it
  narrows (`Chunk.h`; ROM bug kept: `ChunkRestoreRC` leaves rc +0x92), and
  `v_MostFarFromChord`, `v_QDistFromChord`, `GetDirection` (sines and
  cosines generated into `ChunkTables.cpp`).
- Deferred: the orthographic learning (`ORCreateLearnInfo`/`ORTraining`,
  about 17 KB with its letter-shape database), which the Notepad never
  reaches.

## 2026-09-28: the cursive readings put right (round 11)

- **Port bug: FillSHR's bracketing xrs** (`recognition/LowXrFeatures.cpp`,
  ROM 0x0027ea0c).  The ROM stores the four xrs that bracket each xr at
  `[sp+0x194]`, `0x198`, `0x19c`, `0x1a0` and reads them back as an array;
  the port had assigned the last two the other way round in all six
  cases.  The height classes were unaffected (absolute differences) but
  every shift class was negated.  Fixed; `test_LowLevel`'s `TestFillSHR`
  pins it (a maximum between two minima: height 9, shift 11 - the old
  order gave 4).  The printed-stroke `cursive.ns` now reads "ton to" (was
  "For to").
- **How it was isolated**: `test_XrMatrix`'s `TestIdealWords` reads
  "ton", "on", "no", "mum", "to", "nun", "lo" made of their letters'
  ideal xrs, capitals allowed (the Notepad's rc +0x1e 0x3f) and not -
  each reads as itself first, so the matcher, `xrlv` and the capitals
  were sound.  `SetXrWordFieldType`'s capitals and exchange's
  element-to-xr switch were checked against the disassembly case by case
  and agree; FillSHR did not.  PhatWare's GPL release of a descendant of
  ParaGraph's recogniser (`docs/next-steps.md`, "A reference for the
  cursive reader") named the xr types and showed the disagreement - it is
  a reference for meaning only, never transcribed.
- **The joined-up demo's o** now arrives at its top right and goes over
  the top, as a cursive o does (it went up to the top centre and straight
  down the left, leaving no top arc): `cursive-joined.ns` reads "on" 82,
  "no" 90, "Mom" 67 ("mum" fifth), "to" 86, "nun" 76 (were "OR", "bb",
  "maps", "to", "Rap").
- **"mum" and "nun" lose to the scrub gesture**: their synthetic stems
  are retraced exactly, three or more alternating turns over 110 degrees;
  `TestScrub`/`ValidTurnSequence` agree with the ROM, so it is the
  drawing; the scrubs erase nothing and the strokes go down as ink words
  (0x1a in the paragraph's text).  New host trace `NEWTON_TRACE_ARBITER`
  (`tools/host/README.md`) prints each arbitration's units, scores and
  winner.

## 2026-09-28: the cursive reader's post-processing (round 10)

- `EvaluateAndSortAnswers` (0x00337ee8) real (`recognition/XrPost.h`,
  `XrPostCalc.cpp`, `XrPostEval.cpp`): the letter table's rules turned out
  to be bytecode for a stack machine (`CalculateQueueResult`, transcribed
  from the disassembly - the decompiler cannot follow its switches), with
  74 functions in a table (`Functions`, generated with the bytecodes'
  lengths); `EvaluateCharQuality`, `EvaluateAnswers`, the side reasoning
  (two tables in the initialised RAM area, generated by address), the
  letter boxes, the missing crosses and `CheckDigitsLine`.  ROM bugs kept
  (`GetXrCorr`'s whole bytes, `ReturnZeroIfDoubleSkip` that can never
  succeed, `CalculateCurvature`'s half-length "middles", `CalculatePow` for
  a negative power).  NOT YET: the diacritics' directions (French/German
  letter sets) and a fixed-string field's readings.
- It scores only close calls between good answers, so `cursive.ns` reads
  as before.  A joined-up demo, `cursive-joined.ns` (ctest
  `host.NewtonCursiveJoined`), writes five words in one stroke each; the
  answers are recorded in the recognition README ("Joined-up writing").
- An o's rule decoded by hand from the trace (`NEWTON_TRACE_RULES=1`
  prints a queue's bytes) - the evidence that the bytecode is read as the
  ROM reads it.
- `romtable.py` writes the bytes of a C string outside printable ASCII as
  octal escapes (the side-reasoning tables hold Mac Roman letters).

## 2026-09-28: the cursive reader's answers - the first cursive word typed (round 9)

- **The readings** (`recognition/XrAnswers.cpp`):
  `MakeAndCombRecWordsFromWordGraph`/`MakeRecWordsFromWordGraph` - the
  word graph made into readings, scored again from the letters, sorted
  (the graph with them), scaled to 0..100 and cut (rc +0x1a, +0x16).
- **Which strokes each word is**: `FillRecwordSplitInfo`,
  `connect_trajectory_and_answers`/`_letter` (and the unnamed
  0x002d48cc), `GetStrokeNumber`, `GetBegEndOfStroke`,
  `AddStrokesOfSymbol`, `AttachLostStrokeToWord`, `FillSplitInfoFromRWG`.
  ROM bugs kept: `FillSplitInfoFromRWG` tests the next symbol's `sym`
  where its `type` was meant; the stretches leak when a stroke belongs
  to an earlier word.
- **Training data**: `LHAddEntry` (an entry added by making a new block)
  and `GCFillLearningHandle`.  DEVIATION: the 'LDRC' entry is the host's
  parameter block, sized by sizeof.
- **The word domain reads**: `TXrWordDomain::Group`/`Classify`/
  `Reclassify`/`ClassifyXrWord`/`Dispose`, `TXrWordUnit` (Make,
  IXrWordUnit, IDispose, GetWordBase/Slant/Size, GetTrainingData,
  DisposeTrainingData) and `GetTraceFromStrXrUnit`.  DEVIATION: a word
  unit's interpretations sized by sizeof (the ROM's are 0x10 bytes) -
  the first run with 0x10 read a stray handle in `SetWordBase`.
- `GCTryToRecognize` goes on after the graph: readings, split
  information, training data, and answers nought.  `cursive.ns` types
  "For to"; `test_XrAnswers` (new) and ctest `host.NewtonCursive` check
  it.  `EvaluateAndSortAnswers` is NOT YET.
- **The rules' whereabouts** (`recognition/XrRules.cpp`): `PDFGetRule`,
  `PDFGetCharAddress`/`VarAddress`/`ConnectionAddress`/`RuleAddress`,
  `PDFReturnNumberOfBits`/`Index`/`BitNumber`; `pdfMaskArray` from
  romtable.py (`XrRulesTables.cpp`, in regenerate.py).  The ROM's rules:
  87 characters, 374 variants, 63 connections.
- Why the synthetic "ton" reads "For": the capitals flags allow a capital
  at every word start (rc +0x1e = 0x3f) and the vocabulary is there (rc
  +0x08 = 0x0f); "ton" is not among `xrlv`'s five answers - decided before
  the NOT YET re-scoring.  The cursive trace prints the flags.
- `docs/recognition/README.md` had 88 cp1252 dashes in the middle of its
  UTF-8 (an earlier edit's); they are UTF-8 again.

## 2026-09-28: the cursive reader's xr reader (round 8)

- **The matrix** (`recognition/XrMatrix.h`/`.cpp`): `xrcm_type` and its
  lines, `CountWord`/`CountLetter`/`CountSym`/`CountVar`/
  `MergeVarResults`, the trace (`TraceAlloc`, `TDwordAdvance`) and the
  layout (`CreateLayout`), and the hand-written assembly column loops
  `CountXrAsm`/`TCountXrAsm` (read with disasm.py: the prototype's first
  word rotated by eight, the xr read as two words; the traced one breaks
  ties the other way).  DEVIATION: the trace is carved on eight-byte
  boundaries so the pointers in it are aligned.
- **The Viterbi** (`Xrlv.cpp`): `xrlv` and every `Xrlv*` function;
  `XrlvCHLXrlvPos` from the disassembly (its stack rectangles lost by the
  decompiler).  ROM quirks kept: a constant (0x2a5778) standing for a
  single-letter word's letter before, the two-back size check measuring
  the overlap against the letter just before, a first letter's capital
  penalty booked against the last, the symbol cache overrunning into the
  next symbol's entry (DEVIATION: slack after the last).
- **The dictionaries** (`XrLex.cpp`): `GF_VocOrLexSymbolSet`,
  `Enum_fcn9CB`/`Lex_fcn9CB`, `GetWordAttributeAndID`,
  `AssignDictionaries`; Airus gained `AEnum_NextSet9` (selector 9 routed)
  and `AL_NextSet9`.
- **The graph** (`XrWordGraph.cpp`): `xrw_algs`, `create_rwg_ppd(_node)`,
  `GetCMPAliases`, `fill_RW_aliases`, `SortGraph`, `FreeRWGMem`,
  `GetSymBox`, `GetBaseBord`; and `SetMultiWordMarksWS`/`Dash`
  (`CursiveReader.cpp`).  `ParaGraph.cpp` gained `HWRStrChr`,
  `HWRStrRev`, `IsPunct`, `GetVarRewcapAllow`, `GetVarPosSize`.
- `GCTryToRecognize` now calls `xrw_algs`: `cursive.ns`'s "to" comes out
  of the graph as "to" first.  The answers are NOT YET, so it still ends
  as ink (-9).
- Tests: `test_XrMatrix` (new), `host.NewtonCursive` checks both words'
  graphs.  ctest 109/109; coverage 11599 citations, 0 bad, 6624 of 16671
  functions (39.73%); open-apps: only the Sound Recorder fails;
  `cursive.ns` clean under `NEWTON_HEAPCHECK=5` three runs out of three.

## 2026-09-28: the cursive reader's low level whole

- `FindDArcs` and its group (`recognition/LowDArcs.cpp`, 17 functions,
  from the disassembly): an upper element and the lower one after it
  described in an `SZD_FEATURES` block and judged an S or a Z
  (`CheckSZArcs`: a new element 0x23/0x24 between the arcs) or the sides
  of a d's bowl (`CheckDArcs`, `CheckBackDArcs`: 0x25/0x26), the sticks
  either side turned into arcs.  `CheckDArcs` reads two box widths
  through unaligned loads that take the halfword before the one named.
- `xt_st_zz`, `AnalyzeLowData` and `low_level` themselves: the low level
  is whole, and `GCTryToRecognize` calls it.  With a cursive letter set
  "ton" is cut into 13 xrs and "to" into 8; the reader stops at
  `xrw_algs` (-9, the word marked 0x400).  `test_LowLevel`'s `TestDArcs`
  and `TestLowLevelWhole`; `test_WordDescriptors` and ctest
  `host.NewtonCursive` now expect -9; six runs under `NEWTON_HEAPCHECK=5`
  clean.  Stage 3 (`xrw_algs`, 65 functions and about 28 KB not done)
  sized and planned in `docs/next-steps.md`.

## 2026-09-28: the cursive reader's lk_duga, and xt_st_zz but FindDArcs

- **lk_duga** whole (`recognition/LowLkDuga.cpp`): `prevent_arcs`,
  `conv_sticks_to_arcs`, `del_before_after_circles` and the loop
  neighbours over `NxtPrvCircle_type` (15 functions), and
  `delete_UD_before_DDL`; `cos_horizline`, `xHardOverlapRect`,
  `yHardOverlapRect`, `HardOverlapRect` (`LowGeometry.cpp`), `brk_left`
  (`LowSide.cpp`).  `TestLkDugaWhole`: the uou's o is left as its loop
  0x22, the crossing lk_cross coded (too short a loop) taken out.
- **xt_st_zz's passes** (`recognition/LowXtSt.cpp`, new): 50 functions,
  about 30 KB, every one from the disassembly - the late strokes
  (FindDelayedStroke, placement_XT_ST and its four placements, DoubleXT,
  the quotes, punctuation, insert_drop, RestoreApostroph with four
  unnamed helpers, IsNearI), find_umlaut, find_angstrem, placement_X,
  FindMisplacedParentheses, the breaks (make_different_breaks,
  GetDxBetweenStrokes, GetTraceBoxInsideYZone, CalcDistBetwXr),
  del_close_MAX_MIN, redirect_sticks, CheckSequenceOfElements and the
  rest.  `TestXtSt`.  NOT YET: `FindDArcs`'s group and `xt_st_zz` itself,
  so none of it is called yet.
- Worth knowing for what is left: the unaligned-halfword trap again -
  `conv_top_elem_to_ST` works out a box's width and height by
  subtracting two unaligned words, whose low halves are the right less
  the left and the bottom less the top (the decompiler says the
  heights); `RestoreApostroph`'s widening of the dot's box the same way
  moves its left and right, not its top and bottom.  Several functions
  here use the element after one in the specl array (its crossing
  partner, or simply the next slot) as scratch: `insert_drop`,
  `DoubleXT` (two after), `O_GU_To3Elements`.

## 2026-09-28: the cursive reader's first xr stream; colons; lk_cross

- **exchange** (`recognition/LowExchange.cpp`): the special elements
  written as xrs - each code to an xr type by its height band, the
  penalty (`AssignInputPenaltyAndStrict`), the link to the next
  (`GetLinkBetweenThisAndNextXr` over `CalculateLinkWithoutSDS`,
  `CalculateStickOrArc`, `CalculateLinkLikeSZ`), last-in-letter
  (`MarkXrAsLastInLetter`), the points mapped back to the original
  trace and each xr's box, and `check_xrdata`/`PutZintoXrd` putting in
  the crossing a gap stands for.  The ROM copies GetBoxFromTrace's box
  into the xr with unaligned loads whose low half is the halfword before
  the address (a load at the top's address yields the left): the order
  that comes out is left, top, right, bottom.  The ROM's memcpy copies
  from the top down when the source is below the destination, so
  PutZintoXrd's overlapping move is a memmove.
- **FillXrFeatures** (`LowXrFeatures.cpp`): the writing's slant
  (`GetCurSlope`), each xr's height class and shift over the four xrs
  that bracket it (`FillSHR`; two limit tables that were function-local
  arrays copied onto the stack, generated as `kSHRRatioLimits`/
  `kSHRShiftLimits`), and its direction (`FillOrients` over `GetBlp`,
  `GetVect`, `GetAngle`).  ROM quirk kept: a stroke end first in the list
  would read the merits' byte before the first, which is the last shift
  class's (the two arrays are laid out one after the other).
- **RestoreColons, PostFindSideExtr** (`LowRestore.cpp`): two dots one
  over the other found to be a colon and moved to the break nearest
  their middle across; the side bends found after the codes were given.
- **lk_cross** (`LowLkCross.cpp`, 32 functions): `analize_sticks`,
  `analize_circles` (with `CrossInfoType`/`FillCrossInfo`,
  `GetMaxDxInGamma`, `Isgammathin`, `CheckSmallGamma`,
  `Decision_GU_or_O_`, `IsDUR`/`IsShapeDUR`, `is_DDL`), and
  `del_inside_circles` (`IsOutsideOfCrossing`, `CheckInsideCrossing`,
  `IsInnerAngle` over `IsRightGulfLikeIn3`, `Restore_AN`), with the
  point-in-polygon test `IsPointInsideArea`/`IsPointOnBorder` (its ray
  runs from x = 1 to the point).  Two places read an element's array
  neighbour as its crossing partner (`SPEC_TYPE` + 1, as the ROM's +0x14
  and +0x16 loads do).
- **lk_duga's first passes** (`LowLkDuga.cpp`): `arcs_processing` folds
  an extremum that is only the tip of a stroke's end into it (the end
  becomes an arc, 9..0xc, or the extremum takes the end's mark), over
  `DyLimit`, `IsDx_Dy_in_arcs_OK`, `IsDx_Dy_in_tips_OK` and `IsTipOK`;
  `delete_CROSS_elements` takes out the loops too short to be letters
  (`ins_third_elem_in_circle` keeping a tall one as 0x1b or 0x17);
  `check_IUb_IDf_small` sets a stick's band.  `lk_duga` itself and the
  circle-neighbour passes are NOT YET.
- `test_LowLevel`: `TestExchange`, `TestRestore`, `TestLkCross`,
  `TestLkDuga`.

## 2026-09-28: the cursive reader's low level, round 4

- `Circle` (`recognition/LowCircle.cpp`): the loop finder - a foot
  between two tops tried as an o, a, d, g, b or e's loop, the nearest
  pair of points on the way down and up (`Clash_my`) judged by the
  yardsticks `Ruler0`/`circle_type` work out, a closed loop marked as a
  crossing pair 'c'/'d'.
- `FindSideExtr` (`LowSide.cpp`): a side's bend (`SideExtr`,
  `IsTriangledPath`, `TriangleSquare`, `ClosedSquare`, two unnamed
  helpers) moving a hooked stroke start or end.  coverage.py wants an
  unnamed function cited exactly `(unnamed)`, the note after it.
- `Cross` (`LowCross.cpp`): the crossing finder (`Grab`, `Clash`,
  `DrawEnds`, `ChkMrgCrs`, `AnyCrosCont`) over the `eps0`..`eps3` tables;
  ROM quirk: a 9's end is copied from `ipoint0` through an unaligned
  `ldr`'s low half.
- `lk_begin` (`LowBegin.cpp`): the elements' codes (`init_proc_XT_ST_CROSS`,
  `process_ZZ`, `process_AN`, `process_curves`, `DefineWritingStep` over
  `delta_interval`); ROM quirks: the break between strokes is written
  into a freed array slot, and `process_ZZ`'s join is unreachable.
- `Adjust_I_U` (`LowAdjust.cpp`): a narrow bottom recoded an i's (7) or
  a u's (8).
- `low_type`'s +0x70/+0x72 named (`fStep`, `fStepKind`); `const1` is 26
  shorts, not 8.
- Tests: `test_LowLevel`'s `TestCircle`, `TestSides`, `TestCross`,
  `TestCodes`, `TestIU`.  ctest 108/108; coverage 11359 citations, 0 bad,
  6402 of 16671 functions (38.40%); open-apps: only the Sound Recorder
  fails; `cursive.ns` under `NEWTON_HEAPCHECK=5` clean.

## 2026-09-28: the cursive reader's Pict and angl

- `Pict`, AnalyzeLowData's first element finder, whole (`LowPict.cpp`,
  59 functions, about 34 KB): the stroke descriptions (`_SDS_TYPE`,
  `iMostFarDoubleSide`, `StrElements`, `RareAngle`), the heights
  (`BildHigh`, `RelHigh`), the level straight strokes (`SPDClass` over
  `FieldSt` and the trained `maxA/maxCR/minL_H_end` tables, `YFilter`),
  dots (`Dot`, `maxX/maxY_H_end`), the upright sticks (`VertStickBorders`,
  `VertSticksSelector`), the hatch finder (`HatchureS` and its eighteen
  helpers), `InStr`, `SlashArcs`, `FantomSt`, `FillCross`, `Recount`; and
  `angl` with `store_angle`/`angle_direction`/`cos_vect` (`LowAngles.cpp`).
  Commits a95c376, d02ec5a, 87c4fa2.
- Found on the way: ParaGraph's mark 7 is a level stroke (a dash or a
  bar), not an upright stick - the trained tables refuse anything steep;
  the decompiler's handling of unaligned halfword loads misnames fields in
  a dozen places (`CrookCalc`, `FillCross`, `HatchureS`), so every such
  copy was taken from the disassembly.
- ROM reads of unset or out-of-range memory in `SlashArcs`, `LowStFiltr`
  and `RMinCalc` are replaced by nought or -2 (DEVIATION), `FantomSt`'s
  division by a zero-length line guarded.
- test_LowLevel: `TestPictPieces`, `TestPict` (a word through the base
  line into Pict), `TestAngles`.  ctest 108/108; coverage 11301
  citations, 0 bad, 6353 of 16671 functions (38.11%).

## 2026-09-28: the cursive reader's base line

- `transfrmN`, the base-line finder, and everything under it:
  `LowPunct.cpp` (the stroke tests - commas and brackets, leading and
  trailing punctuation, an i's dot, an umlaut, a bar, a t's stem - and
  `extract_all_extr`), `LowGeometry.cpp` (`QDistFromChord`, `is_cross`,
  `FindCrossPoint`, `cos_pointvect`), `LowLine.cpp` (the gaps and glitches
  in a line of extrema and what they are made: `find_gaps_in_line`,
  `find_glitches_in_line`, the three `glitch_to_*`, `all_susp_extr`,
  `bord_correction`, `num_bord_correction`; tables `TG1`/`TG2`/`H1`/`H2`/
  `CS` generated), `LowClassify.cpp` (`classify_strokes`,
  `classify_num_strokes`, `numbers_in_text`), `LowBorders.cpp`
  (`SpecBord`, `calc_med_heights`, `FillRCNB`, `line_pos_mist`,
  `transfrmN`) and `BaselineAndScale` (`const1` generated).  Then
  AnalyzeLowData's first passes (`LowAnalyze.cpp`).  45 functions, about
  44 KB.  `test_LowLevel`'s `TestBaseline`: synthetic arches come back
  with the right height and lower border and the trace rescaled to them;
  an ascender and a descender are found and left out of the lines.
- Every one of these was read from the disassembly; the decompiler lost
  most of their conditions (its `SBORROW4` chains, and a pointer loaded
  from a literal pool it inlined as constants - `BaselineAndScale`'s
  `const1`).  `EXTR`'s +8 turned out to be one short, the stroke's
  shift, not two bytes; low_type's +0x7c..+0x9b are the thresholds
  `DefLineThresholds` sets.

## 2026-09-28: the cursive reader's low level begun

- `recognition/LowLevel.h` (`LowLevel.cpp`, `LowFilter.cpp`,
  `LowExtr.cpp`, `LowBaseline.cpp`, `LowTables.cpp` generated by
  romtable.py): the `low_type` block and its memory, the strokes
  (`InitGroupsBorder`, `GetGroupNumber`), the trace utilities, the
  engine's integer roots, the filters (`Errorprov`, `PreFilt`, `Filt`,
  `PSProc`/`NewIndex`), the extremum finders (`Extr`, `BigExtr`,
  `DirectExtr`, `MarkSpecl`/`NoteSpecl`), the element list operations,
  and about thirty pieces of the base-line finder `transfrmN` (the
  smoothed lines, the suspect-extremum passes, the medians).  84
  functions, about 24 KB; 305 functions (189 KB) left below `low_level`.
  `test_LowLevel`.  `low_level` is not called yet.
- Read in the assembly where the decompiler went wrong: `BigExtr`'s
  direction is two shorts it showed as signed bytes (and it adds each
  coordinate with its weight's sign rather than multiplying, a quirk);
  `NoteSpecl` failed to decompile at all; `neibour_susp_extr`'s average
  is `__rt_sdiv`'s quotient where the decompile used the remainder;
  `ixMin`/`ixMax` tail-call `iMidPointPlato`, which the decompile lost.
- ROM bugs kept: `InitGroupsBorder` writes one group past the array when
  full; `GetGroupNumber` answers its argument's address for a point in
  no stroke; two functions read an unset register for an unexpected
  kind.

## 2026-09-28: the cursive lock-up was heap damage at boot

- `cursive.ns` locked up one run in three in the heap's compaction.  A
  new host heap walker (`NEWTON_HEAPCHECK`, `host/HostHeapCheck.h`: the
  newt heap walked after allocations and before each `DisposPtr` - block
  sizes, parents, master pointers, the free list against the free
  blocks - stopping with the C stack) caught it at boot, 196
  allocations in: `CreateTrigramHeader` (ROM 0x002d4cbc) asked
  `HWRMemoryAllocHandle` for the ROM's 0x98 bytes, and the host's
  `TrigramHeader` is 0xa8 (its three trailing words pointer-sized), so
  the memset zeroed the next block's header.  Allocated by `sizeof` now
  (DEVIATION).  It runs on every boot (`GetLetterWeights` ->
  `LIBeginWeights` -> the word domain's `LoadVocAndData`), which is also
  the one-off boot stall in `GetLetterWeights` noted before; the 'STXR'
  bisect had only moved the layout.  18 of 18 runs clean (3 of 6 locked
  up before); a whole boot checked at every allocation and open-apps
  every 20th are clean.  ctest `host.NewtonCursive`.
- ROM bug found by the same runs (`test_Newt` failing now and then under
  the sanitizer): `WordRecog`'s +0x68, the running mean of stroke
  heights, is never initialised - the ROM writes it only in the mean
  itself (0x002751d4) - so it starts as heap rubbish and its products
  overflow.  Kept, with the ARM's wrapping arithmetic
  (`WordRecogIsStrokeTooWide`, `WordRecogAddStroke2`).

## 2026-09-28: the cursive reader, stage 1 - writing reaches it

- The GC layer's word descriptors (`recognition/WordDescriptors.h`): the
  list of eight, the segmenter's words written into them, a word after a
  dash joined to the one before (`GCMergeWordDesc`), the trace a word is
  read from (`GCWDGetTrace`, `GCMergeLinesAndRemoveDash`);
  `GCGroupStrokes`/`GCTryToRemoveLastWords` take descriptors as the ROM
  does.  `GCTryToRecognize`'s frame (`recognition/CursiveReader.h`): the
  base line (`GCFillBaseLineParameters`, `SetRCB`, `GetInkBox`), the
  recognition data locked (`GCLockRecognitionData`,
  `TDictChain::LockChain`); `rc_type`'s +0xf8 and +0x108 are host
  pointers now.  `test_WordDescriptors`.
- The strokes-to-xrs domain and its unit (`recognition/StrXrDomain.cpp`):
  `TStrXrDomain` (classify, group on line and in boxes, `DomainParameter`
  bar `SetStrXrRC`, `SetParameters`, `SetStrXrFieldType`), `TStrXrUnit`,
  `CallGroupAndClassify`, `GroupAndClassifyStrokes`, `GCClassifyStrokes`,
  `GCReleaseRecResults`, `WriteRecResults`, `GCWriteRW`,
  `GCFillRecParmStruct`, `GCAllocRecTrace`; the word domain's
  `SetUpChains`/`AdjustRecParmStruct`.  `src/host/demo/cursive.ns` with
  `NEWTON_TRACE_CURSIVE=1`: "ton" and "to" in two words, each reaching the
  reader, which fails at the (NOT YET) low level.
- ROM bugs kept: extra strokes walked while the index is below the stroke
  number; the dash's removal renumbering the wrong entry; the caller's r8
  answered by `GCMergeLinesAndRemoveDash`; an uninitialised r6 tested in
  `GroupAndClassifyStrokes`.
- Found: an intermittent lock-up in the host heap's compaction with a
  cursive letter set, which goes away when the 'STXR' block does not load
  its own letter table (next-steps has the bisect).

## 2026-09-28: the test agent and the debug hooks

- `testing/TestAgent.h` (0x00226a40-0x0022bbb8, `docs/testing/README.md`):
  `TTestAgent`, the `'tagt` application world (`InitTestAgent`), its
  `'tste` event handler and idle proc, `TTestReporter`/`TAgentReporter`,
  `TMessageQueue`, the `'tstp`/`'tsps` part handlers; `TestNatives.cpp`:
  `ActivateTestAgent`/`DeactivateTestAgent`, the newt world's
  `TNewtTestScriptEventHandler`, the `Test*`/`TestM*` natives, `debug`
  (`FindForm`, `DebugHashValue`), `DebugRunUntilIdle`, `DebugMemoryStats`,
  `StdioOn`/`StdioOff`, `HobbleTablet`.  `RemovePackage` added to the
  package manager (packages on a store NOT YET, so it deinstalls).
- The journal is now played by the agent's idle proc, as on the machine:
  the host inker's `JournalAgentIdle` DEVIATION is gone (the unit tests,
  which have no agent, still call it).  `journal.ns` activates the agent
  as its test manager and plays the strokes as one stroke file - one at a
  time they came three seconds apart (the agent idles that long after a
  replay ends) and were read as four words.
- ROM bugs kept: `TestReportErrorValues`/`AgentReportDirect` formats
  short of arguments, a data file asked of the manager also queued with
  an unset kind.  DEVIATIONs: natives answer nil rather than report
  through a nil reporter; the queue pointer cleared when the agent goes.
- ctest `host.NewtonTestAgent` (`src/host/demo/testagent.ns`).  Testing
  natives: 32 of 38 answered.

## 2026-09-28: a read word no longer also left as ink

- The journal demo's replayed "tor" was followed by an ink word of the
  same strokes.  Not the journal: any word written away from the text
  with remote writing on (the caret path of `TEditView::HandleWord`) did
  it.  The ROM keeps the best child in r8 and never clears it, so on the
  two caret paths it answers its caller's r8 - in `HandleWordUnit` the
  word's text pointer.  The host started from nil, so `HandleWordUnit`
  answered false, the aeWord's result was 0, the unit handler did not
  claim the unit, `TArbiter::DoArbitration` marked the at-once winner
  claimed and invalid, and `CleanUp` expired its strokes into ink.  Now
  ported as the ROM does it (the bug commented); `journal.ns` and ctest
  `host.NewtonJournal` check the page reads "ton tor" and nothing more.
- Checked on the way: the ROM bug `DoArbitration`'s last loop carries
  (marking the unit in hand, not the gathered entry) is real - r5 is never
  reloaded (0x002089ec).

## 2026-09-28: the journal - strokes recorded and played back

- `testing/Journal.h` (a new area, `src/testing/`, `docs/testing/
  README.md`): `JournalRecordAStroke` (called by `StrokeCentral::
  IdleStrokes` while recording), `JournalReplayHandler` (timing,
  `GetNextTabletSample`, the stroke file), `JournalInsertTabletSamople`,
  `JournalStopReplay`, and the natives `JournalStartRecord`,
  `JournalStopRecord`, `JournalReplayAStroke`, `JournalReplayALine`,
  `JournalReplayStrokes`, `JournalReplayBusy`; the tablet's bypass
  (`StartBypassTablet`/`StopBypassTablet` over the host tablet's driver
  state, the window's pen ignored while bypassed) and `InsertTabletSample`.
- The test agent that plays the journal on the machine is NOT YET: the
  host's inker task runs its idle proc's journal half every tick
  (`JournalAgentIdle`, DEVIATION).  Journal binaries keep their words
  big-endian (DEVIATION, so a journal is portable).
- ROM quirks kept: a replayed stroke's last point is replaced by the
  pen-up (the demo's "ton" comes back as "tor"), the bypass outlives the
  replay, a format 1 JournalStroke's binary has eight bytes too many, a
  format 2 stroke is moved in the wrong words.
- ctest `host.NewtonJournal` (`src/host/demo/journal.ns`), `test_Views`'s
  `TestJournal`.

## 2026-09-28: PictToShape - a picture turned into shapes

- `PictToShape` (0x000dd6dc) over `DrawPicture`'s toShapes path: the
  `OpcodeProcs` table and its eleven procs, `storeShape`/`flushShape`,
  `MungeStyleFrame`, `StylesEqual`, `GetNSFont`/`StyleToNSFont`/
  `GetNSPattern`, `FlushAnyInk`, `ImpossibleToDraw`, `MapFPoint`
  (`views/PictureShapes.cpp`, `qd/PicPlay.cpp`; `docs/qd/README.md`'s "A
  picture turned into shapes").  `ParsePicCodes` now fills the ROM's
  `fProc*` fields and calls the procs where the ROM does (including the
  second, positive call after a state opcode), keeps 0x81a1's style and
  0x81a3's text for them, and `DrawPicture` answers the shapes.
- The pattern forms both ways: `MakeNSPattern`, `MakeGrayPattern`,
  `BlackOrWhitePat`, `MonochromePat`, `GrayToRGB` (`qd/Ports.h`), and
  `GetPattern` reconstructed in full (packed colours, `'grayPattern`,
  `'ditherPattern` frames; the host had only the standard patterns and
  eight-row binaries).
- `PicPlay` holds Refs now (the ROM's does), so `test_PicPlay` starts an
  object heap.  The recognition area's natives are all answered.

## 2026-09-28: MungeShape and MungeBitmap

- `views/ShapeVerbs.cpp`: `MungeShape`/`DoMungeShape` and the eight point
  and rectangle turners; `toolbox/Matrix.h`: the 3x3 16.16 matrices
  (`MxInit` ... `MxMove`, `RotateMatrix`, `TransformPoints`, `idMatrix`),
  which make `TStroke::Rotate`/`Scale` real (they only updated the box).
- `qd/MungeBitmap.cpp`: `MungeBitmap` and its five routines (`RotBitmapL`/
  `RotBitmapR` transposing 32 x 8 blocks into a new 'pixels object,
  `FlipBitmapH`/`V`, `RotBitmap180`), `Tilable`; the bit-reversal table
  `bitFlip` generated (`qd/BitFlipTable.cpp`).  The bits are read as the
  ARM's big-endian words.  ROM quirks kept: a half turn moves the rows'
  padding to their start, skips a few middle bytes for sizes not a
  multiple of sixteen and does nothing under sixteen bytes; FlipBitmapH
  does not give its row buffer back; DoMungeShape leaves a drawn shape at
  the origin.  NOT YET: `RotTiledBitmap` (screen-sized bitmaps, tiles in
  a large binary on a store).
- `FMungeShape`'s centre: the decompiler reads the y wrong (an unaligned
  load's rotation); the disassembly gives the box's middle.

## 2026-09-28: strokes nobody read grouped into ink

- `recognition/WordSegment.h`: ParaGraph's word segmenter (`WordStrokes`
  and the twenty `WS_*` functions, 0x0026e8e8-0x00271da0) - the line's
  histogram along x, the gaps, the line height, pitch, slope and word
  distance learnt as it goes - and the net that says whether a gap is a
  space (`NeuroNetWS`, `Rget_answer`, `EXP`; the tables generated into
  `WordSegmentTables.cpp` by `romtable.py`).  `toolbox/FixedMath.cpp`
  gained `FixMul32`, the library's 24.8 multiply.
- `recognition/InkGroups.h`: the IG and GC layers
  (`IGGroupAndCompressStrokes`, `IGCompressStrokes`, the group's upkeep,
  `GCGroupStrokes`, `GCResizeAndLockGResHandle`, ...) and
  `NewGetTraceFromStrokes`/`GetTraceFromStrokes` (the trace the ParaGraph
  library reads; the letter styles' `DoLearning` waited on it too).
  `IGGroupAndCompressStrokes` was transcribed from the disassembly: the
  decompiler loses its 64-bit returns.
- The stroke world's side: `AddExpiredStroke` and `ExpireAll` now group,
  `IGCompressGroup`, `CompressGroup`, `ExpireGroup`,
  `ExpireUsingCommand` (the aeRawInk/aeInkWord command to the view, and
  the once-a-day memory warning) and `WRecEndInkStrokeGroup`;
  `HandleExpiredStroke` hands its stroke over (it only took the ink off
  before).  `StrokeCentral`'s `fUnused24`/`fUnused3c` turned out to be the
  group's count and the expire proc.
- A ROM quirk found and kept: `Recognize`'s `HandleBulkStrokes` gives the
  grouped ink to `AddWordInfo`, which keeps only word infos with a word,
  so the ROM's `Recognize` answers nothing for unread strokes.
- `recognize.ns` checks both: unread strokes to `Recognize` come back as
  nothing, and "ton" written twice on a view that reads nothing reaches
  its `viewRawInkScript` as two pieces of four strokes.
- NOT YET: the word descriptors (the cursive recogniser's side of the GC
  layer).

## 2026-09-28: the shape verbs and the last recognition natives

- `views/ShapeVerbs.cpp`: `FindShape` (`DoFindShape` over `PointInShape`,
  `DistanceFromRect` and `qd/Rects.h`'s `DistanceFromLine`), `GetShapeInfo`,
  `MakeInk`, `StrokeInPicture`, `AnimateSimpleStroke`; `WedgeBox` (a stub
  until now) answers the quarter of the box a wedge starts in.  ROM bugs
  kept: `DoFindShape` compares a distance with the path's first slot as a
  Ref (four times the distance it holds), a filled oval or wedge ignores
  what `PointInShape` answers, and the polygon's fake handle and the ink's
  expanded strokes leak; `AnimateSimpleStroke` offsets the stylus picture's
  bounds by their own top left (doubled, not taken back).
- `ink/CICConvert.cpp`: the codec's converter (`ConvertData`,
  `ConverterRun`, `ProcessNewStroke`/`LongStrokeNear`/`ShortStrokeNear`)
  and `InkConvert` over it.  Host bug found: the codec seam took format 2
  to be "the old uncompressed ink" and refused it; it is the codec's own
  older, headerless code-book-2 format (`ReadNewStroke` reads it,
  `InkConvert` writes it for 'ink), and `TCICInkCodec` now reads it.
- `ConvertDictionaryData`, `AddUnit`, `HandleInkWord`,
  `MoveCorrectionInfo` - the last with two ROM bugs: the offsets go on as
  Refs, and the native table gives it three arguments where the function
  reads four, so its new offset is whatever the ARM stack held
  (DEVIATION: nil on the host).
- Left: `MungeShape` and `PictToShape` (next-steps, item 3), and
  `TEditView::TrackDistort`.

## 2026-09-27: deferred recognition

- `views/Rerecognize.h`: writing already on the machine read again -
  `Recognize` (`RecognizeStrokes`, `BulkUnitHandler`,
  `HandleBulkStrokes`, `gBulkStrokes`), `RecognizeInkWord`,
  `RecognizeTextInStyles`, `RecognizePara`/`RecognizePoly` and their
  natives, the two `RerecognizeWord`s with `ParagraphViewWordHandler`/
  `PolygonWordHandler`, `DrawCheckmark`.  Under them the controller's
  `RecognizeInArea` with `SpecialGetAreasHit`/`SpecialHandler`/
  `SpecialExpireStroke` and `gLastWordEndTime`, `MakeRerecognizeArea`,
  `BuildRecConfigForDeferred`, `StrokeCentral::New` (the ROM's
  constructor) and `AddExpiredStroke` (its CIC grouping NOT YET),
  `CountTStrokes(TUnit*)`.  The paragraph answers commands 0x19 and 0x1a
  (`RecognizeInkCommand`, `RecognizeRangeCommand`, `GetCachedRange`) and
  its double tap now reads an ink word again (the two branches that
  were NOT YET); `TPolygonView::RealDoCommand` answers 0x19.
- `src/host/demo/recognize.ns`, ctest `host.NewtonRecognize`: "ton"
  written, and the same strokes read by all four; "ton ton" on the page.
- Found on the way: a NewtonScript `Length` of a string is its bytes
  (terminator included), so a script's offsets want `StrLen`; a view's
  `viewClass` carries flags above the class number.

## 2026-09-28: the cursive recogniser's letter styles

- `InstallWordRecognizer` and ParaGraph's cursive recogniser short of its
  reading: `recognition/ParaGraph.h` (the engine's memory, character
  classes, letter table and learning infos, `SetRamParaData`),
  `XrDomains.h` (the 'STXR' and 'XRWR' domains; the word domain's whole
  `DomainParameter` over an `XRWORDPARAM` kept at the ROM's byte offsets),
  `WordRecognizer.h` (`TWordRecognizer`, `SetupXRD`, the letter weights
  and learning-data natives), `LetterShapes.h` (the Letter Shapes slip's
  natives over the ROM's `letterimages`).  22 natives answered; tables
  from `romtable.py` (`ParaGraphTables.cpp`).
- `ReadCursiveOptions` now calls `SetUpRosetta`/`SetUpParaGraph`, so the
  letter set chooses the word recogniser as on the machine; the host's own
  `SetWordRecognizer` calls are gone.  `SetUpRosetta` asks Gestalt for the
  CPU speed, so the kernel now answers the MP2x00's StrongARM at 162 MHz
  (`gMainCPUType`, `gMainCPUClockSpeed`, `InitCPUGlobals`,
  `hal/System.h`'s `LowLevelGetCPUType`/`GetCPUClockSpeed`).
- `TDomain::DomainParameter` answers a value, as the ROM's does (the
  WRec domain's comment that it did not was wrong).
- Correction: Rosetta is Apple's printed recogniser, not ParaGraph's
  Calligrapher; ParaGraph's is the cursive one (README and CLAUDE.md
  fixed).
- `nsfunctions.py --refs NAME` lists the ROM's NewtonScript functions that
  call a native or send a message by that name.
- The newtonscript host's stand-in for the boot now makes the System soup
  and a default letter set, which the recogniser's installation reads.
- ctest `host.NewtonLetterStyles` (`src/host/demo/letterstyles.ns`).

## 2026-09-27: packages loaded from the host

- `newton --package file.pkg` (repeatable) and a .pkg dropped onto the
  window install a package through the package manager
  (`host/HostPackages.h`, `docs/packages/README.md`'s "Loading a package
  from the host"): a queue, a `'scpt` event to the newt world naming the
  root view's `hostPackages:Install`, `LoadPackage` from a block of the
  package's own.  `TNewtWorld::PreMain` gained the host hook
  `gNewtHostPreMain`.  The window accepts dropped files (`shell32`).
- `packages.py --extract` gained `--relocatable` and `--rename OLD=NEW`:
  a ROM package's refs are image addresses, which crashed the importer
  when an extracted one was loaded from memory; rebased, a renamed copy
  of Formulas installs beside the ROM's (`GetPackages()` lists it).
  ctest `host.NewtonPackage` checks it.
- Host note: `<mutex>`/`<string>` cannot be included in a file built
  with the Newton include paths (libc++'s locale support finds
  `intl/Locale.h` for `<locale.h>`); `<atomic>` is fine.

## 2026-09-27: the package manager

- **The package manager** (`packages/PackageManager.h`, 0x0015bf00-
  0x0015fe48, 0x00161b68-0x00161f90): the 'pckm task started by
  `InitialKSRVTask`, `TPackageEventHandler` (begin-load, next part,
  install part, remove, registry, safe-to-deactivate, backup walk), the
  events (`PackageEvents.h`), `TPMIterator`, `InstallPackage`,
  `LoadPackage`, `DeinstallPackage`.  The part handlers
  (`PartHandlers.h`, `FramePartHandler.h`: 'form, 'auto;
  `stores/PackageStore.h`: 'soup via `InitPackageSoups`, the tail of
  `InitQueries`), `CPackagePipe`, `FramesException`.
  `LoadHighROMFramesPackages` now sends the ROM's packages to the manager
  as the ROM does; `GetPackages`, `PidToPackage`, `GetPackageStores`,
  `IsPackage` go over it.  Boot, `open-apps.ns` and `assist-tasks.ns`
  unchanged (compared against the previous commit's build).
- **The "extrasState" DEVIATION was the ROM's own code**: `TNewtWorld::
  PreMain` sets the extras soup's `extrasState` to `'initialized` after
  loading the packages.  Now done there, as the ROM does.
- Host bugs found: the package names went to NewtonScript byte-swapped
  (the directory's UniChars are big-endian; `GetPackages` showed empty
  titles) - the manager now turns them round once; a part's remove
  object went through a 32-bit `long` and was truncated on removal; the
  newt world's fork opened its port while the forking world was still
  running, and the host's single current-port global left the parent
  holding (and later closing) the fork's port (`TNewtWorld::
  ForkConstructor` puts it back); the app world's event buffer is doubled
  for the host's wider events.
- ROM bugs kept: `docs/packages/README.md`, "ROM bugs kept".

## 2026-09-27: the lock-ups, the clock, and the day view

- **`FrameDirty`** (`stores/SoupNatives.cpp`): `EntryDirty` as a script
  sees it; the Time Zones application asks it of a city's entry.
- **The host clock jumped 19.4 minutes after boot.**  `ULong` is
  pointer-sized on the host, so an `Int64`'s `lo` can hold more than 32
  bits; `HostSteadyClock` put the whole tick count in `lo` as well as its
  high part in `hi`, and once the 3.6864 MHz count passed 2^32 `CompDiv`
  counted the high part twice.  The time read 2^32 ticks ahead and every
  delayed call due in the window fired over and over (384,899 times in a
  25-minute run).  Fixed in both places: `HostSteadyClock` keeps `lo` to
  32 bits and `CompMath`'s `Value` reads only its low 32 bits.  Found with
  a scratch hook starting the steady clock just short of the wrap.
- **The Time Zones home city "lock-up"** was an endless repaint:
  `TRootView::UpdateDefaultButtonAndCaretSlip` had been transcribed as
  doing one thing per call, so a default button that stopped being the
  key view's was dirtied on every update for ever (27,332 repaints of the
  Schedule button in one scripted run), which starved the pen.  The ROM
  dirties the old view and takes and dirties the new one in one pass.
  `tools/host/stacksample.py` (a running host's busy thread sampled
  without a debugger) and `NEWTON_TRACE_UPDATE` (each region repainted)
  found it.  The city lists themselves are closed by their own close box,
  which is how the ROM's scripts are written.
- `newton --headless` longer than 582 seconds overflowed a 32-bit
  TTimeout; it sleeps a minute at a time now.
- The host starts the Newton's clock at local time (the Newton's clock
  keeps local time; `time()` is UTC).
- **The 2010 bug, reproduced**: walking Setup on a 2026 host sets the
  date back to 17 September 1992 - `TimeInSeconds` is a 30-bit integer
  of seconds since 1993.  Kept; `docs/curiosities.md` has it.
- Pattern handles were allocated at the ROM's 0x1c-byte PixelMap plus
  eight rows, where the host's PixelMap is bigger: every pattern made
  from rows (the five standard ones included) wrote past its handle.
- Shape binaries imported from the ROM (`'boundsRect`, `'rectangle`, ...)
  are turned into the host's byte order by `ObjectAreaImport`
  (`nsfunctions.py --binary-classes` lists the classes).
- `Disasm(fn)`, a host function printing a script's bytecode.

## Finishing the recognition system, as planned in next-steps.md (2026-09-27 to 2026-09-28)

The plan and round-by-round progress that `docs/next-steps.md` carried
while the recognition system was finished - the deferred recognition,
the letter styles, the shape verbs, and the whole of ParaGraph's cursive
and digit readers - moved here verbatim when it was done (each round also
has its own entry above).  Its section headings are demoted one level.

### Now: finishing the recognition system

The owner asked (2026-09-27) for the recognition system to be put to bed,
then for the testing system.  What is left of recognition is its natives
(`natives.py --unbound`, the recognition area: all 116 answered since
2026-09-28), in the order planned:

1. ~~**Deferred recognition**~~ - DONE 2026-09-27 (`views/Rerecognize.h`,
   `docs/recognition/README.md`'s "Deferred recognition", ctest
   `host.NewtonRecognize`).  The grouping of unread strokes into ink is
   DONE too (2026-09-28, `recognition/InkGroups.h` over ParaGraph's word
   segmenter `WordSegment.h`; `HandleExpiredStroke` hands strokes to it);
   `Recognize` still answers nothing for them, as the ROM's own does.
2. DONE (2026-09-28, `docs/recognition/README.md`'s "The cursive
   recogniser and the letter styles"; the cursive engine's reading is
   NOT YET - measured below) **Letter styles**: `DoCursiveTraining`, `GetLetterWeights`/
   `SetLetterWeights`, the letter-shape natives, `RosettaExtension`.
3. DONE (2026-09-28, `views/ShapeVerbs.cpp`,
   `docs/views/README.md`'s "Questions asked of shapes") **Shape verbs**:
   `MakeInk`, `FindShape`, `GetShapeInfo`, `StrokeInPicture`,
   `AnimateSimpleStroke` (and `WedgeBox`, a stub until now).  NOT YET:
   - ~~`MungeShape`~~ DONE (2026-09-28, `views/ShapeVerbs.cpp`,
     `qd/MungeBitmap.cpp`, `toolbox/Matrix.h`; `MungeBitmap` too) bar
     `RotTiledBitmap` (a screen-sized bitmap turned in tiles out of a large
     binary on a store, over `TTile`).
   - ~~`PictToShape`~~ DONE (2026-09-28, `views/PictureShapes.cpp` over
     `DrawPicture`'s toShapes path, `docs/qd/README.md`'s "A picture
     turned into shapes"; `GetPattern` now takes every pattern form and
     `qd/Ports.h` has `MakeGrayPattern`/`MakeNSPattern`).  The picture's
     text becomes text boxes but is still not *drawn* by DrawPicture.
4. DONE (2026-09-28) `InkConvert` (over the codec's converter
   `ConvertData`, `ink/CICConvert.cpp`), `ConvertDictionaryData`,
   `MoveCorrectionInfo`/`AddUnit`/`HandleInkWord`; the boot's `UseWRec`
   choice was already made by `ReadCursiveOptions` (item 2).  NOT YET:
   `TEditView::TrackDistort` 0x000a9634 (dragging a selected shape's
   corner to distort it, which `MungeShape`'s neighbours would draw).

#### The cursive reader (ParaGraph's xr engine), measured

Measured 2026-09-28 with `analysis/callgraph.py build/MP2x00US
GCTryToRecognize__FP13PS_point_typeP15GCWordDescrTypeP7rc_typeP17GCGroupParmStruct
CallGroupAndClassify__FP12TStrXrDomainP10TStrXrUnitP11TStrokeUnitUiN24`:
**715 functions reached, 663 not done, about 431 KB** - twice the whole
of Rosetta - and a lower bound, since the domains' own `Classify` calls
reach it through function pointers (`TStrXrDomain::Classify` is 56 bytes).
The biggest pieces: a digit and number reader over "chunks" of writing
(`Digits` 24 KB, `SearchDigit_S`/`_K`/`_L`/`New_SearchDigit_V` 17-24 KB
each, `SearchNumber`, `FindPound`, `RecognizeZCCW` - about 110 KB
together), the low-level feature extraction over `low_type`
(`BaselineAndScale`, `transfrmN` 6.4 KB, `Extr`/`BigExtr`,
`line_pos_mist`, `StrElements`), punctuation and apostrophes
(`punctuation`, `RestoreApostroph`), and the lexical correction
(`ChunkCorrectByLexDB`).  The word descriptors the GC layer keeps for it
(`GCWordDescr*`, `GCWriteNewGroupResults`, the rest of
`GCTryToRemoveLastWords`, `InkGroups.h`) come first.  A plan, in the
order the reading reaches things: (1) the word descriptors and
`GCTryToRecognize`'s own frame (`GCLockRecognitionData`,
`GCFillBaseLineParameters`, `GCMergeLinesAndRemoveDash`); (2) the
low-level layer (`low_type`: the trace cut into elements and
extrema - the part once mistaken for Rosetta's feature extraction);
(3) the xr matching against the DTE/PPD tables already loaded
(`ParaGraph.h`); (4) the word search and the lexical DB; (5) the digit
and number reader last, since it is a reader of its own inside the
engine.  Like Rosetta it should sit behind the `TWRecognizer`-style seam
so a modern cursive recogniser can replace it.  Until then a cursive
letter set on the host reads nothing (its writing stays ink).

**Stage 1 DONE (2026-09-28, commits 46030bd, 2a0b8be;
`docs/recognition/README.md`'s "The way writing reaches the cursive
reader"):** the word descriptors (`WordDescriptors.h`), `GCTryToRecognize`'s
frame and the base line handed to the engine (`CursiveReader.h`:
`GCFillBaseLineParameters`, `SetRCB`, `GCLockRecognitionData`), and the
strokes-to-xrs domain that feeds it (`StrXrDomain.cpp`: `TStrXrDomain`,
`TStrXrUnit`, `CallGroupAndClassify` and the rest of the GC layer,
`WriteRecResults`/`GCWriteRW` making each word read a unit).  With a
cursive letter set the writing is now grouped into words and each word
reaches the reader; the reader answers -8 (the low level is NOT YET), so
the word is kept as ink.  `test_WordDescriptors`;
`src/host/demo/cursive.ns` with `NEWTON_TRACE_CURSIVE=1`.  Left of
stage 1: `SetStrXrRC` (0x000651e4, a configuration's `strxrCommands`).

The lock-up found on the way (`cursive.ns` stopping one run in three in
the heap's compaction) was heap damage done at boot: `CreateTrigramHeader`
asked for the ROM's 0x98 bytes and zeroed the host's 0xa8-byte header
over the next block's header - fixed (2026-09-28, `docs/work-log.md`).
The 'STXR' bisect only moved the heap's layout.  `cursive.ns` is now
ctest `host.NewtonCursive` (18 of 18 runs clean, where 3 of 6 locked up).

**Stage 2 sized** (callgraph.py, not-done functions below each root):
`low_level` 389 functions, 213 KB (the trace cut into xrs: `low_type`,
`BaselineAndScale`, `transfrmN`, `Extr`/`BigExtr`, `line_pos_mist`,
`StrElements`, ...); `xrw_algs` 70, 29 KB (stage 3/4: the xr matching and
the word graph); the `Chunk*` digit reader 72, 140 KB (stage 5).  Stage 2
is itself several rounds; a first testable piece would be the trace's
preprocessing and `BaselineAndScale` checked against a word of known
shape, then `Extr` (the extrema) - each layer can be tested on its own
because `low_level` writes an `xrdata_type` (0x18-byte elements) that
can be printed and compared with what the letter shapes imply.

**Stage 2 begun (2026-09-28, commits 9242531, 170373e, bdf5d96, 4334066,
d8a649a; `docs/recognition/README.md`'s "The low level"):** the
`low_type` state and its memory, the strokes, the filters (`Errorprov`,
`PreFilt`, `Filt`, `PSProc`), the extremum finders (`Extr`, `BigExtr`,
`DirectExtr`), the element list operations and about thirty of the
base-line finder's pieces (`LowBaseline.cpp`) - 84 functions, about 24 KB,
each checked by `test_LowLevel`.  Left below `low_level`: 305 functions,
189 KB.  The next piece is the rest of `transfrmN` (32 functions, 38 KB:
`classify_strokes`, `bord_correction`, `line_pos_mist`, the gap and
glitch finders, `calc_med_heights`, `extract_all_extr` and the
punctuation tests under it), which completes `BaselineAndScale` and
gives the first check against a word of known shape; then
`AnalyzeLowData`'s passes and `exchange`.  At this round's pace that is
seven or eight more rounds for `low_level`, and the whole reader
(`xrw_algs`, the lexical search, the digit reader) perhaps fifteen.
Working notes: the decompiler mangles this code's signed-byte and
two-result patterns (`__rt_sdiv` answers the quotient in r0 and the
remainder in r1; a direction kept as two shorts shows as bytes), so each
function's arithmetic is checked in the assembly (`analysis/disasm.py`),
and a struct holding pointers (`SPEC_TYPE`, `EXTR`, `low_type`) is
`sizeof`-allocated on the host.

**Stage 2, round 2 (2026-09-28, commits b66b2ca, 3089d57, 65ba664):** the
base-line finder is whole - `transfrmN` and the 32 functions below it
(`LowPunct.cpp`, `LowGeometry.cpp`, `LowLine.cpp`, `LowClassify.cpp`,
`LowBorders.cpp`) and `BaselineAndScale`, 38 functions and about 41 KB -
and the first end-to-end check passes: synthetic arches 40 high on y = 200
come back as a height of 40 on a lower border of 200, the trace rescaled
to 0x2796..0x27e6 (`test_LowLevel`'s `TestBaseline`).  AnalyzeLowData's
first seven passes are done too (`LowAnalyze.cpp`).  Left below
`low_level`: 267 functions, 148 KB - the rest of `AnalyzeLowData` (`Pict`,
the circle finder `Circle` with `work_with_circle`/`Orient00` and the back
and forward circles, `angl`, `FindSideExtr`/`PostFindSideExtr`, `Cross`,
the `lk_*` passes over sticks, circles and arcs, `Adjust_I_U`, `xt_st_zz`
with its dozen helpers, `RestoreColons`) and `exchange` (the xrs written:
`FillXrFeatures`, `AssignInputPenaltyAndStrict`, `check_xrdata`,
`MarkXrAsLastInLetter`, `GetLinkBetweenThisAndNextXr`).  Revised estimate:
at this round's pace (about 45 KB a round) three to four more rounds for
`low_level`, and the whole reader perhaps twelve.

**Stage 2, round 3 (2026-09-28, commits a95c376, d02ec5a, 87c4fa2):**
`Pict` whole (`LowPict.cpp`: the stroke descriptions, the dashes, dots,
hatches and crossings, `VertSticksSelector`'s upright sticks, `FantomSt`,
`FillCross`, `Recount`; 59 functions, about 34 KB) and `angl`
(`LowAngles.cpp`, 4 functions), with `CreateSDS`/`DestroySDS`.
`test_LowLevel`'s `TestPict` takes a word through the base line and
AnalyzeLowData's first steps into Pict (a dash marked 7, a dot 8, every
stroke described); `TestAngles` finds a hairpin's corner.  Worth knowing
for the rest: mark 7 is a *level* straight stroke, not an upright stick;
the decompiler reads an unaligned `ldr` at a word + 2 as the halfword there
when a `strb` of its low byte takes the halfword *before* it - check every
such copy in the disassembly.  Left below `low_level`: 207 functions,
115 KB - `Circle` (26 functions, 10 KB: `work_with_circle`, `Clash_my`,
`circle_type` and the `is_*_circle` tests), `FindSideExtr` (8 KB), `Cross`
(8 KB), the `lk_*` passes, `Adjust_I_U`, `xt_st_zz`, `RestoreColons`,
`PostFindSideExtr`, and `exchange` (20 KB).  At this pace (about 36 KB a
round) three more rounds for `low_level`; the whole reader perhaps eleven.

**Stage 2, round 4 (2026-09-28, commits cd697fb, 12949ca, 6d79cb8,
b20942c, 4462175, c65b08d):** `Circle` (`LowCircle.cpp`, 26 functions),
`FindSideExtr` (`LowSide.cpp`, 10, two of them unnamed), `Cross`
(`LowCross.cpp`, 6), `lk_begin` (`LowBegin.cpp`, 11) and `Adjust_I_U`
(`LowAdjust.cpp`) - about 55 functions and 25 KB, each with a test in
`test_LowLevel`; the `eps0`..`eps3` and `nbcut` tables and the rest of
`const1` from romtable.py.  AnalyzeLowData now runs, by hand in the test,
from the start through `lk_begin` and `Adjust_I_U`, and the cursive "uou"
comes out coded (a start and end at tops, three tops, four bottoms, the
o's crossings).  `low_level` is still not called.  Left below it: 157
functions, 90 KB - `lk_cross` (`del_inside_circles`, `analize_sticks`,
`analize_circles` and their helpers, about 12 KB), `lk_duga`
(`arcs_processing`, `conv_sticks_to_arcs`, the circle neighbours, about
10 KB), `xt_st_zz` (the t-bars, umlauts, quotes and punctuation,
`make_different_breaks`, `FindDArcs`: the biggest, about 30 KB),
`RestoreColons` (3 KB), `PostFindSideExtr` (3 KB), and `exchange` with
`FillXrFeatures` (about 12 KB: its layout and the tables it needs are in
`docs/recognition/README.md`'s low-level section).  The quickest route to
a first xr stream is `exchange` next - the test can call it after
`Adjust_I_U` without the passes in between - then the passes in the
order AnalyzeLowData calls them.  Revised estimate: about three more
rounds for `low_level` (this round did about 25 KB, every function from
the disassembly), and the whole reader perhaps ten.

**Stage 2, round 5 (2026-09-28, commits edb3d06, 94c1eb6, 7e8b3df,
44f6286):**
`exchange` and `FillXrFeatures` (`LowExchange.cpp`, `LowXrFeatures.cpp`:
the first xr stream - `test_LowLevel`'s `TestExchange` takes the "uou"
through to breaks at each end, 5 upper and 4 lower extrema, points and
boxes inside the trace; `penlDefX`/`penlDefH`, `xr_type_merits`,
`ratio_to_angle` and FillSHR's two limit tables from romtable.py),
`RestoreColons` and `PostFindSideExtr` (`LowRestore.cpp`: `TestRestore`
moves a colon written last back between two u's), and `lk_cross`
(`LowLkCross.cpp`, 32 functions: sticks, loops, the point-in-polygon
test - `TestLkCross` codes the uou's o as a closed loop).  About 60
functions and 42 KB; and of `lk_duga` (`LowLkDuga.cpp`, `TestLkDuga`)
the arc, loop and stick passes: `arcs_processing` (with `DyLimit`,
`IsDx_Dy_in_arcs_OK`, `IsDx_Dy_in_tips_OK`, `IsTipOK`),
`delete_CROSS_elements`/`ins_third_elem_in_circle` and
`check_IUb_IDf_small`.  Left below `low_level`: the rest of `lk_duga` (30
functions, about 11 KB: `lk_duga` itself, `prevent_arcs`,
`conv_sticks_to_arcs` over `cos_horizline`, `del_before_after_circles`
and the circle neighbours over the `NxtPrvCircle_type` block -
`check_before_circle`, `check_after_circle`, `check_next_for_*`,
`UpElemBeforeCircle`/`DnElemBeforeCircle`, `Is_8`, `O_GU_To3Elements`,
`HardOverlapRect` - and `delete_UD_before_DDL`; the disassembly is
0x002fa2f8-0x002fd920) and `xt_st_zz` (67 not done, about 40 KB: the
t-bars, umlauts, quotes and punctuation, `make_different_breaks`,
`FindDArcs`), then wiring `low_level` into `GCTryToRecognize` (the
order is AnalyzeLowData's: `lk_begin`, `lk_cross`, `lk_duga`,
`Adjust_I_U`, `xt_st_zz`, `RestoreColons`, `PostFindSideExtr`; then
`exchange`).  Estimate: `lk_duga` one round, `xt_st_zz` one or two, then
`low_level` is whole; the reader after it (`xrw_algs`, the lexical
search, the digit reader) perhaps seven or eight more.

**Stage 2, round 6 (2026-09-28, commits 25a1bd7, 948b6e4, b04803c):**
`lk_duga` whole (`LowLkDuga.cpp`: `prevent_arcs`,
`conv_sticks_to_arcs`, `del_before_after_circles` and the fifteen
circle-neighbour functions over `NxtPrvCircle_type`,
`delete_UD_before_DDL`; `cos_horizline` and `x/y/HardOverlapRect` in
`LowGeometry.cpp`; `TestLkDugaWhole` takes the uou through it), and of
`xt_st_zz` (`LowXtSt.cpp`) everything but `FindDArcs`: 50 functions and
about 30 KB - the late strokes found and placed, quotes, punctuation and
`RestoreApostroph` (with four unnamed helpers), umlauts, angstroms, the
crossed-out x, the parentheses, the breaks weighed
(`make_different_breaks`, `GetDxBetweenStrokes`,
`GetTraceBoxInsideYZone`), `del_close_MAX_MIN`, `CheckSequenceOfElements`
(`TestXtSt`).  Left below `low_level`: `xt_st_zz` itself (240 bytes; its
order is in `LowXtSt.cpp`'s header) and `FindDArcs`'s group (about 10 KB:
`CheckSZArcs` and `CheckDArcs` are 2.9 KB each, the rest small; they
share an `SZD_FEATURES` block of 0x44 bytes on the ROM's stack - +0 the
low_type, +4/+8 the two elements looked at, +0xc a new element, +0x10..
+0x20 x, y, the initial x and y and the point map); then `low_level`
and `AnalyzeLowData` themselves and the wiring into `GCTryToRecognize`.
Estimate: one round for `FindDArcs`, `xt_st_zz` and the wiring; the
reader above it (`xrw_algs`, the lexical search, the digit reader) about
seven more.

**Stage 2 DONE, round 7 (2026-09-28, commit 548e364):** `FindDArcs` and
its group (`LowDArcs.cpp`, 17 functions and about 10 KB, all from the
disassembly: the S/Z and d-bowl finders over `SZD_FEATURES`), `xt_st_zz`
itself, `AnalyzeLowData` and `low_level` - **the low level is whole** -
and `GCTryToRecognize` now calls `low_level`.  `test_LowLevel`'s
`TestDArcs` (an S gets its 0x23 element between the arcs) and
`TestLowLevelWhole` (the uou from its trace to its 13 xrs through
`low_level`); with a cursive letter set `cursive.ns` cuts "ton" into 13
xrs and "to" into 8 and the reader stops at `xrw_algs`, -9 (ctest
`host.NewtonCursive` checks both; clean under `NEWTON_HEAPCHECK=5`).

**Stage 3 DONE, round 8 (2026-09-28, commits cfc92ea, 1f1ffc2, efe50d9):
`xrw_algs` whole** - the matrix (`XrMatrix.h`: `xrcm_type`, `CountWord`,
`CountLetter`, `CountSym`, `CountVar`, `MergeVarResults`, the trace and
layout, and the two hand-written assembly loops `CountXrAsm`/`TCountXrAsm`
transcribed register by register), the Viterbi (`Xrlv.cpp`: all of
`xrlv`, `XrlvCHLXrlvPos` included), the dictionaries it asks what may come
next (`XrLex.cpp`, over two new Airus routes: `AEnum_NextSet9` and the
lexicon's `AL_NextSet9`), the word graph (`XrWordGraph.cpp`:
`create_rwg_ppd`, `GetCMPAliases`, `fill_RW_aliases`, `SortGraph`,
`GetSymBox`, `GetBaseBord`) and `SetMultiWordMarksWS`/`Dash`; tables from
romtable.py (`XrReaderTables.cpp`).  `test_XrMatrix`: six letters of the
ROM's table each read their own ideal xrs best, and `xrlv` reads the
ideal xrs of l and o as "lo" first.  Wired into `GCTryToRecognize`: with
a cursive letter set `cursive.ns`'s "to" comes out of the word graph as
"to" first, "ton" as For/ER/Eon/FR/EN (`NEWTON_TRACE_CURSIVE=1`; ctest
`host.NewtonCursive` checks both graphs; clean under
`NEWTON_HEAPCHECK=5`).  The host still answers -9 after the graph.

**Stage 4 begun, round 9 (2026-09-28): the answers, and the first
cursive word typed.**  `MakeAndCombRecWordsFromWordGraph`/
`MakeRecWordsFromWordGraph` (the graph made into readings, sorted, scaled
and cut - `XrAnswers.cpp`), `FillRecwordSplitInfo` and its helpers (which
strokes each word of a reading of several is: `connect_trajectory_and_*`,
`AddStrokesOfSymbol`, `AttachLostStrokeToWord`, `FillSplitInfoFromRWG`),
`GCFillLearningHandle` over `LHAddEntry`, and the word domain's own
reading - `TXrWordDomain::Group`/`Classify`/`Reclassify`/`ClassifyXrWord`
and `TXrWordUnit` - so an STXR unit becomes an 'XRWR' word unit, the
arbiter hands it to `TWordRecognizer`, and the page types it.
`cursive.ns` read **"For to"** then ("ton to" since FillSHR was put right,
below; ctest `host.NewtonCursive` checks the
answers and the page's text; `test_XrAnswers` the readings, the split
information and the training data).  The rules' headers are walked too
(`XrRules.cpp`: `PDFGetRule` and its address helpers, checked against
the ROM's 87 characters' rules in `test_XrMatrix`).

**Stage 4, round 10 (2026-09-28): the post-processing.**
`EvaluateAndSortAnswers` is real (`XrPost.h`, `XrPostCalc.cpp`,
`XrPostEval.cpp`; `docs/recognition/README.md`, "The post-processing"):
the letter table's rules are little programs, and the stack machine that
runs them (`CalculateQueueResult`, from the disassembly) and all 74
functions of their `Functions` table are there, with `EvaluateCharQuality`,
the side reasoning, the boxes, the missing crosses and `CheckDigitsLine`.
It only scores close calls between good answers (the best at least rc
+0x100 = 60 and no more than rc +0x102 = 10 ahead), so `cursive.ns` reads
as before; `test_XrMatrix` runs hand-made queues and the ROM's rules for
an l and an o, and a joined-up demo (`src/host/demo/cursive-joined.ns`,
ctest `host.NewtonCursiveJoined`) writes "on", "no", "mum", "to", "nun" in
one stroke each: they read "OR", "bb", "maps", "to", "Rap" - "no" was the
one scored, its o's rules sinking "Do"/"no" below "bb".  Left of stage 4:
`CheckDiacriticsDirections`/`AnalyseDiacriticsDirection` (only for a
French or German letter set, rc +6 bits 2-3), `MakeRecWordsFromGraph`/
`MakeNewPath`/`FillRecWordsElement`/`MergeTwoRecWordsSets` (the readings
of a fixed-string field's graph, rwg type 2), and `ORCreateLearnInfo`/
`Orto*` (about 2 KB; only with rc +0xb2 bit 6, which the Notepad does not
set).

**Stage 4, round 11 (2026-09-28): the readings put right.**  The poor
readings (and their capitals) were a port bug, found by isolating the
stages (`docs/recognition/README.md`, "Joined-up writing"): words made of
the letters' ideal xrs read as themselves with the Notepad's capitals
allowed (`test_XrMatrix`'s `TestIdealWords`), so the matcher and `xrlv`
were sound; the fault was **FillSHR**, whose four bracketing xrs had the
last two swapped in all six cases, negating every shift class
(`test_LowLevel`'s `TestFillSHR`).  Fixed: `cursive.ns` reads "ton to";
with the demo's o drawn as a cursive o is (its join arriving at the top
right), `cursive-joined.ns` reads "on" 82, "no" 90, "Mom" 67 ("mum"
fifth), "to" 86, "nun" 76.  "mum" and "nun" then lose to the scrub
gesture - their synthetic stems are retraced exactly, a zig-zag -
and go down as ink words; `TestScrub` agrees with the ROM, so that is the
drawing (`NEWTON_TRACE_ARBITER=1` prints each arbitration).  Left of
stage 4 as above; then the `Chunk*` digit reader (only for a field that
allows numbers, rc +0xb6; 82 not done, about 146 KB), three or four
rounds.  Other stages might hold slips like FillSHR's - a transcribed
store order is the thing to check: the rest of FillXrFeatures
(FillOrients) agreed with ParaGraph's own later source where compared,
and the published source (below) is the quickest way to find a
suspect.

**Round 12 (2026-09-28): the reader's leftovers.**  Done: `SetStrXrRC`
(a configuration's `strxrCommands`, byte commands reaching the host's own
fields by their ROM offsets); the readings of a graph of alternatives
(`MakeRecWordsFromGraph`, `MakeNewPath`, `FillRecWordsElement`,
`MergeTwoRecWordsSets` - a fixed-string field's graph, read twice, once
for a number and once for a word, and merged); **learning** - `DoLearning`
now hands the pen's trace (`GetTraceFromStrokes`, which was there all
along; the NOT YET note named a wrong address) to the word domain, and a
word info's unit id is read back right (`UnitID` read a host ULong out of
two UniChars, so `DoIndexedLearning` found no recogniser and crashed):
`cursive.ns` reads "ton" again with learning on, learns it, and the
letter weights are no longer the defaults; and the digit reader's context
(`Chunk.h`: `ChunkAllocCtx`, `ChunkCleanUp`, `IsChunkNumbers`,
`ChunkModifyRC`/`ChunkRestoreRC`, `ChunkWriteParamCtx`), called where
`GCTryToRecognize` calls them, and the first of its geometry
(`v_MostFarFromChord`, `v_QDistFromChord`, `GetDirection` over
`ChunkTables.cpp`).  Left:
- **The orthographic learning** (only with rc +0xb2 bit 6 / +0xb8 bit 3,
  which the Notepad never sets): `ORCreateLearnInfo` over `OrtoCreate`,
  `OrtoGetmem`/`OrtoCalcSize`/`OrtoResize`/`OrtoFasten`, `OrtoEntries`
  (796 B, which the decompiler mangles - read the disassembly) and
  `RemovePointAndSort` (0x00147548-0x00147d70, about 2.5 KB); and
  `ORTraining` (a tail call into `OrtoTraining`, 0x00147e74) over
  `LearnPartsCopy` and `TrainTrajectory` - a letter-shape database of its
  own (`FillNwtSample` over `TraceToOdata`/`RjctAppr` and the DCT
  (`FDCT4/8/16`, `IDCT...`), `AddToDataBase`, `SearchInDataBase` with
  `FirstSearch`/`SecondSearch`, `Occam`, `SQRT32_ORTO`): 56 not done,
  about 15 KB.  The `_LEARN_ARRAY_tag` block goes into the training data
  ('ORTL'), so keep its bytes as the ROM lays them out (big-endian halves;
  the pointer at +0x14 is only a cache, recomputed from +0x04 each time -
  on the host leave it unused).  (`ConfigureArea`'s base-line and grid
  geometry is DONE, 2026-09-28: `ConfigFromFrame`, `GetWordGeom`,
  `GetGridGeom`, the two `FromObject`s - and the STXR domain's geometry
  selectors, which the host had copying the wrong way.)  **This is the
  last of the recognition system that is NOT YET**, bar `AL_NextSet`
  (Airus selector 8 for lexicons), `TEditView::TrackDistort`,
  `RotTiledBitmap` and the French/German accent checks the US ROM never
  reaches.
- **The digit reader** (below).

**The digit reader, sized** (`callgraph.py build/MP2x00US ChunkAllocCtx
ChunkProcessor ChunkModifyRC ChunkWriteParamCtx ChunkPatchXrdata
ChunkRestoreRC ChunkSortAnswers ChunkCorrectByLexDB ChunkCleanUp
--through-done`): 176 functions reached, **102 not done, about 150 KB**.
`ChunkProcessor` (0x002a6b50, 2.6 KB) is the whole of it: the points made
a `tag_WORD_TRACE`, `ExtrWordTrace_V` (its extrema) and `GetLineApprox`
(a polyline approximation, `tag_wapx_type`, with `SetAllDirections`,
`GetDirection`, `v_MostFarFromChord`, `v_QDistFromChord` - about 5 KB
together), `ChunkConstruct` (the writing cut into chunks: `ApxToBrackets`,
`ApxToCLine`, `ChunkFillMainData`, `ChunkMakeStrokes`, `LO_*` - the list
of low objects), then **`Digits`** (24 KB) over the four digit searchers
`SearchDigit_S` (24 KB), `SearchDigit_K` (17 KB), `SearchDigit_L` (3.7 KB)
and `New_SearchDigit_V` (20 KB), `SearchNumber`, `FindPound` (the £ sign,
6 KB), `RecognizeZCCW`, `GetCircles`, `Check_4`, `CutNumberInDigits`,
`DefHeightsForNumber`, and after the xr reader `ChunkPatchXrdata` (1.2
KB), `ChunkSortAnswers` (an unnamed sort at 0x002a4c04) and
`ChunkCorrectByLexDB` (3.5 KB).  In that order, bottom up: (1) the trace,
`ExtrWordTrace_V`, `GetLineApprox` (with `SetAllDirections`; its
`v_MostFarFromChord`, `v_QDistFromChord` and `GetDirection` are done) and
the `LO_*` list (`LO_Create` is a 0x482c-byte block with a pointer at
+0x28 and 0x3c-byte objects from +0x1dc - a host layout of its own; the
ROM's `LO_Destroy` frees it with an inlined `DisposHandle` of the handle
`HWRMemoryAlloc` keeps in front of the block), each testable on a drawn
digit; (2) `ChunkConstruct` and its helpers; (3) `Digits` with
`SearchDigit_L` (the smallest searcher) first, then `_V`, `_K`, `_S`;
(4) the rest, and `ChunkProcessor` itself wired in, with a demo writing
"42" into a numbers field (rc +0xb6 is set by a field whose
recognition flags allow numbers).  Four or five rounds.

*Progress (2026-09-28)*: steps (1) and (2) are done -
`recognition/ChunkTrace.cpp` (`ExtrWordTrace_V`, `GetLineApprox`,
`SetAllDirections`), `ChunkLowObj.cpp` (all eleven `LO_*` and the free
list), `ChunkConstruct.cpp` (`ChunkConstruct`/`ChunkDestroyData`,
`ChunkFillMainData`, `ChunkMakeStrokes`, `ApxToBrackets` with its unnamed
bracket maker, tidier (0x00286fb4) and hook dropper, `ApxToCLine` and
the classes it gives a chunk (300 a line, 400 an arc, 500 mixed, 600
two lines, 700 two arcs, 1400 more), the unnamed reclassing pass
0x00285bc8 (from the disassembly - the decompiler garbles it),
`CreateRealChunkInd`, the arc measures) and, of step (3), the two the
searchers start from (`ChunkPutClassesToLO`, `DefRectForChunks`).
`test_Chunk` draws a 4 and a 2 with a synthetic pen and checks the
turns, the polyline, the chunks (the 4's bent stroke is class 600, its
upright 300; the 2's hook an arc), the brackets and the list.  Left
(`callgraph.py build/MP2x00US ChunkProcessor__FPvP13PS_point_typei
--through-done`): 60 functions, about 124 KB.  **`SearchDigit_L` is not
the small one it looks**: its body (0x0028ddb4-0x0028eb9c, ten unnamed
statics, 3.5 KB) calls seven more unnamed statics that sit inside
`RecognizeZCCW`'s extent (0x0028ffe8, 0x0029082c, 0x002909f0,
0x00290c68, 0x00290de8 - which writes the digit found - and 0x00290e2c)
and `DgtFromDnHorseshoe`'s (0x0028f17c), so it and `RecognizeZCCW`
(4.5 KB) are one piece of about 8 KB; it also reads staff +0x40, which
`Digits` sets.  So step (3) is better begun at `Digits` itself (read its
top level first to see what it sets up and in what order it calls the
searchers), then `RecognizeZCCW` with `SearchDigit_L`; then `_V`, `_K`,
`_S`.  Three or four rounds.

*Progress (2026-09-28, round 3)*: of step (3), `Digits`' top level has
been read (its order: `DefHeightsForNumber`, `ChunkPutClassesToLO`,
`GetCircles`, `SearchDigit_L`, `SearchDigit_K`, `New_SearchDigit_V`,
`SearchDigit_S`, `FindPound`, `Check_4`, unnamed 0x002a09b0 and
0x002a2758, `CutNumberInDigits`, the second-look pass 0x0029ce20, then
with staff +0x50 clear 0x002a1a98, 0x0029e888, 0x002a19ec and
`SearchNumber` until one answers, else 0x0029ccd4; then 0x002a2078,
0x0029fbcc over a scratch block the size of the stroke count,
0x002a0d74, the 0x834 class's objects copied out as (first point, last
point) pairs for the caller, and 0x0029ffc8 deciding the answer's second
bit), and these are done (`recognition/ChunkDigits.cpp`,
`ChunkSearchL.cpp`, `test_Chunk`'s `TestLineAndCircles`, `TestSearchL`,
`TestSecondLooks`): `DefHeightsForNumber` with its four statics,
`GetCircles`, `SearchDigit_L` with its seventeen statics (the $, 2/7, 5
with its bar, 4/9, 3/5/9 tests), the searchers' shared geometry
(`direct_suits`, `distance_between_directions`, `take_next_point`,
`take_prev_point`, `x_in_line`, `x_in_curve`, `cross_with_line`,
`CheckQIntersec`/`XY`), `ThreeToFive`, `RecognizeZCCW` and `Check_4`.
The `DgtFrom*`, `GreyDgtFromELink` and `SignFromTwoSections` statics
that sit between them belong to `New_SearchDigit_V` (it is their only
caller, and they take its `tagLocalStuff`), so they go with it.

Next, in order: (a) the second-look pass 0x0029ce20 - it sorts up to
thirty digits by their first node, runs twelve statics over the sorted
array (0x0029d900, 0x0029dd6c, 0x0029dbd8, 0x0029d808, 0x0029e30c,
0x0029e530, 0x0029e048, 0x0029d428, 0x0029e6bc, 0x0029eaac, 0x0029eeb4 -
the largest, 870 instructions - and 0x002a0740), then `ThreeToFive` and
`RecognizeZCCW`, then files the class-1200 objects between the digits
and writes each digit and gap out as class 0x76c objects; about 2800
instructions in all, and testable by laying digit objects over drawn
writing as `TestSecondLooks` does; (b) `SearchDigit_K` (17 KB); (c)
`New_SearchDigit_V` with its statics (20 KB + 3 KB); (d) `SearchDigit_S`
(24 KB), `FindPound`, `SearchNumber` and the other statics `Digits` runs;
(e) `ChunkProcessor` wired in, `ChunkPatchXrdata`, `ChunkSortAnswers`,
`ChunkCorrectByLexDB`, and a demo writing "42" into a numbers field.
About five more rounds.

*Progress (2026-09-28, round 4)*: (a) and (b) are done -
`recognition/ChunkSecondLook.cpp` (the second-look pass and all twelve
statics, with the variant test 0x002a01dc under 0x002a0740;
`DigitsSecondLooks` in `Chunk.h`) and `recognition/ChunkSearchK.cpp`
(`SearchDigit_K` and its nineteen statics, `find_direct_forward`/
`_backward`); `test_Chunk`'s `TestSecondLookPass` and `TestSearchK` (a 4,
x, 7, #, 8 and % drawn and found).  Next: (c) `New_SearchDigit_V`
(0x00296e04, 20 KB; its statics `DgtFromDnHorseshoe` 0x0028eb9c,
`DgtFromUpCCWArc`, `DgtFromAloneDnCCWArc`, `GreyDgtFromELink`,
`SignFromTwoSections` take its `tagLocalStuff`) - it is the one that
reads a lone 1, which K leaves alone; then (d) and (e) as above.  Three
or four more rounds.

*Progress (2026-09-28, round 5)*: (c) is done - `New_SearchDigit_V` and
all its statics (`recognition/ChunkSearchV.cpp`, 0x00296e04-0x0029bba8
and 0x0028eb9c-0x0028fa14; `ComposeTrace`), and of (d) `SearchNumber`
(`recognition/ChunkNumber.cpp`, with five statics from FindPound's range:
0x002a3608 and 0x002a4608-0x002a4a34) and `FindPound`
(`recognition/ChunkPound.cpp`); `test_Chunk`'s `TestSearchV`,
`TestSearchNumber` (42, 10, 217 and 11 judged numbers after L, K, V and
the second looks) and `TestFindPound`.  Left of (d): **`SearchDigit_S`**
(0x00290ed8-0x00296e04, 24 KB): its top level marks every real chunk
unused (f6C = 0), then runs 0x002926a0 over the writing's width, the
per-chunk passes 0x0029634c and 0x00296470 over the unused chunks,
0x00294fd0, 0x002950d4, 0x00291060, 0x002960d8 and 0x00293f7c over the
whole - 45 unnamed statics in all, the largest 0x002924b4-0x00292ae8,
0x002946d8 and 0x002953f8-0x00295d60; it is the searcher that reads the
signs coded 13 (the bar `FindPound` builds on) and most of the other
non-digit codes, so it is one round of its own.  Then the rest of
`Digits` (its statics 0x002a09b0, 0x002a2758, 0x002a1a98, 0x0029e888,
0x002a19ec, 0x0029ccd4, 0x002a2078, 0x0029fbcc, 0x002a0d74, 0x0029ffc8),
`CutNumberInDigits`, and (e).  Three more rounds.

*Progress (2026-09-28, round 6)*: (d) is done and of (e) `ChunkProcessor`
- the digit reader is whole but for the merge.  `SearchDigit_S` and its
45 statics (`recognition/ChunkSearchS.cpp`; `TestSearchS` reads a full
stop, minus, colon, +, 5 and crossed 7 with their bars, both brackets,
solidus, comma, 0, 6, 3, per cent sign and @ from drawn writing;
`TestFindPound` now takes the bar from S instead of laying it in);
`Digits` whole with every static and `CutNumberInDigits`
(`recognition/ChunkDigitsMain.cpp`; `TestDigits`: 42, 10, 217, 11, 2, 5,
1.1, (42) and 15 numbers, 1:1, "is" - a 1 and a one-stroke 5 - and digits
beside a letter not); `ChunkProcessor` (`recognition/Chunk.cpp`;
`TestProcessor` reads "42" and "10" from points as GCTryToRecognize will
hand them over).  `DigitChar` moved to `Chunk.h` (the ROM writes the
chain out eight times).

**(e) DONE (2026-09-28, round 7) - the digit reader is whole and live.**
The merge (`recognition/ChunkMerge.cpp`, all from the disassembly):
`ChunkPatchXrdata` (the xrs cut down to the runs of strokes that are not
digits, each ended by a break; two breaks and nothing more for a number
alone, so the xr reader has nothing to read), `ChunkSortAnswers` over
the unnamed sort 0x002a4c04 (the xr reader's letters - an o read as a 0,
another letter as the first non-letter the other readings have there -
put among the digits by where their boxes lie, 0x002a4a34 working the
boxes out; brackets written the wrong way round, guillemets and
"(ddd1"-style brackets settled; "d)" marked a list item) and
`ChunkCorrectByLexDB` (the reading walked through the lexical database a
character at a time, the confusable characters - 1 / ( ), 7 ), c ( 1, . ,
- and so on - tried in turn with a 32-deep backtracking stack, 0x002a5414
to 0x002a55bc and 0x002a7078-0x002a7168; then read again as a date with a
'1' taken for a '/', against the ROM's days-per-month table
`kChunkMonthDays` (romtable.py, 0x0037ae10, February 29), the long forms
in place of the reading, the short ones as the second; then an x given a
space before it).  `GCTryToRecognize` calls `ChunkProcessor` where the ROM
does, and `FillRecwordSplitInfo`'s number branch (0x0019e9e8) is real.
`TParagraphView::HandleWord`'s divide by an empty word's length now
throws evt.ex.div0 as the ROM's `__rt_udiv` does (it had trapped on the
host); nothing hands it an empty word now.  Tests: `test_Chunk`'s
`TestMerge`, `test_XrAnswers`' number split, ctest `host.NewtonNumbers`.

**A reference for the cursive reader**: PhatWare, who bought ParaGraph's
recogniser, published a descendant of it under the GPL v3
(https://github.com/phatware/WritePad-Handwriting-Recognition-Engine;
`WindowsTools/NNLegacyTool/` is the oldest tree - LOW/, XRWS/, POST/).
It is a later version and is not the ROM, so it is never transcribed:
it names things (the xr types are its `X_...` codes, `LOW/STD/XR_NAMES.H`:
0x14 `X_UD_F`, a forward lower arc; 0x0e `X_UU_B`; heights 1..13 from
super-uplinear to super-underlinear) and says what a function is for,
and where the ROM and the port disagree with it, the ROM's disassembly
decides.  The FillSHR slip showed up as exactly such a disagreement.

## Finishing packages, as planned in next-steps.md (2026-09-29)

The plan `docs/next-steps.md` carried while packages were finished,
with each item's outcome as it was recorded there, moved here verbatim
when the last reachable pieces were done (each round also has its own
entry above).  Its heading is demoted one level.

### Now: finishing packages

The owner asked (2026-09-29) to finish packages (`docs/packages/README.md`).
Sized with `analysis/callgraph.py build/MP2x00US <roots>` (functions not
yet done below the roots, and their bytes; a lower bound - indirect calls
are not seen).  In order, what a third-party package and the ROM's own
need first:

1. ~~**Units**~~ - DONE (2026-09-29, `packages/Units.h`,
   `docs/packages/README.md`'s "Units"; `test_Units`, ctest
   `host.NewtonUnits`): the export and import tables, the pending
   imports, `ResolveImportRef` over the host's `RelocateImportRefs`,
   `InitRExMagicPointerTables`, and the six unit natives; the ROM's five
   exporting parts register their seven units at boot.  With it
   `BackupPatchPackage` (nil) and `RestorePatchPackage` (0).  Left of it:
   `GetEntryFromLargeObjectVAddr` (a package's store entry, which the
   `client` slots of `CurrentImports`/`PendingImports` would carry - nil
   until packages are on a store, (5)).
2. ~~**The `'dict` and `'comm` part handlers**~~ - DONE (2026-09-29,
   `recognition/DictPartHandler.h`, `packages/FramePartHandler.h`'s
   `TCommPartHandler`; `docs/packages/README.md`): registered at boot in
   the ROM's order ('form, 'dict, 'auto, 'comm - 'book waits on (7)).
   Tested at the function level (`test_Dictionaries`, `test_Units`); no
   package with either part was to hand to install whole.
3. ~~**Streamed sources**~~ - DONE (2026-09-29, `packages/PackageLoader.h`,
   `PartPipe.h`; `docs/packages/README.md`'s "Streamed sources";
   `test_PackageManager`'s `TestStreamed`): `TPackageLoader`, the 'pipe'
   world (`TPipeApp`, `TPipeEventHandler`), `CPartPipe` and the manager's
   stream branches.  A streamed frames part is one flattened (NSOF)
   object, so an ordinary .pkg cannot be streamed - `newton --package`
   stays on the memory path.  Its endpoint side (`TEndpointPipe`,
   `SuckPackageFromEndpoint`) waits on the comms area.
4. ~~**Large binaries on a store**~~ - DONE (2026-09-29; the
   large-object layer `stores/LargeObjects.h`, the large binaries
   `stores/LargeBinaries.h`, the ephemerals `stores/Ephemerals.h`;
   `docs/stores/README.md`'s "Large objects" and "Large binaries";
   `test_LargeObjects`, `test_LargeBinaries`, ctest `host.NewtonVBO`).
   `TPixelMapCompander`, a store bitmap's default compander, is DONE too
   (2026-09-29, `stores/PixelMapCompander.cpp`: LZ over row-delta
   filtered pages).  Still NOT YET of the object layer: `TLrgObjStore`,
   objects made from compressed streams (`LODefCreateFromComp`), the
   backup progress callback (`TLOCallback`).
5. ~~**Packages on a store**~~ - DONE (2026-09-29, `packages/StorePackages.h`,
   `StorePackageNatives.cpp`, `stores/PackageObjects.cpp`;
   `docs/packages/README.md`'s "Packages on a store"; `test_PackageManager`'s
   `TestOnStore`, ctest `host.NewtonPackageStore`): `newton --store f
   --package x.pkg` stores the package (store:SuckPackageFromBinary) and
   the next boot activates it again.  Left of it: relocating a page to a
   base (`RelocateFramesInPage`, not needed on the host), XIP packages,
   the progress callback, `LODefCreateFromComp`, a card's 'stor event
   (`StorageCardInserted`/`MountStore`), `RestoreSegmentedPackage` over
   `CPackageArchivalPipe` (11 functions, about 1.5 KB at 0x0010d190-
   0x0010d9xx: a package restored from its segments), `SuckPackageFromEndpoint`
   (comms), `StopFrameSound`.  `SuckPackageOffDeskTop` is DONE (2026-09-29,
   over `utility/StdioPipe.h`'s `CStdioPipe` - the host's own files).  (The failure under
   `NEWTON_HEAPCHECK` was a host runtime bug, fixed 2026-09-29: a task
   switched out on its way back from a system call lost the call's answer
   - `docs/work-log.md`; ctest `host.NewtonPackageStoreSlow`.)
6. ~~**1.x packages**~~ - DONE (2026-09-29, `StorePackageNatives.cpp`,
   `docs/packages/README.md`'s "The 1.x packages"; ctest `host.NewtonOneX`):
   `Activate1.XPackage`, `DeActivate1.XPackage`, `Remove1.XPackage`,
   `1.XPackageToVBO`, the store's package directory and the 1.x
   `NewPackage`.  `GetCardReinsertionInfo` (a card's patch package) is
   NOT YET.
7. **The `'book` part handler** over the book reader - the handler and
   `TLibrarian::BookAvailable`/`BookRemoved` are 11 functions, 5.6 KB, but
   they stand on the book reader itself (`TLibrarian`, 49 methods; the
   19 `books` natives), a subsystem of its own.  The ROM's help book is
   refused for want of it.
8. **Protocol parts' class info** - a `'code`-kind part is raw ARM code
   registering protocol implementations (the ROM's ScreenBuffer and
   ScreenDrivers packages).  The host cannot run it; recorded, not ported
   (the host has its own screen driver).

## Earlier work (as recorded in next-steps.md before 2026-09-27)

The last run of work closed, in order:

- **QuickDraw pictures played back** (`qd/PicPlay.h`, `docs/qd/README.md`,
  "QuickDraw pictures played back"): `DrawPicture`, `ParsePicCodes` and
  `GetPicBits` over the picture's own bytes, so the World Clock slip the
  Assistant's "time in Paris" opens shows its world map; a picture shape's
  frame is now read big-endian by `MakeShape`.  Text, curves, paths and the
  picture turned into shapes are NOT YET.

- **a meeting in the day view** (`views/MeetingView.h`, `docs/views/README.md`,
  "A meeting in the day view"): `TMeetingView`, `LayoutMeeting`,
  `GetMeetingTypeInfo`/`GetMeetingIcon`, so the Assistant's "schedule lunch
  with Daniel" slip now opens Dates on the day with the meeting in it.  With
  it two host bugs: every pattern made from rows wrote past its handle (the
  heap broke far away, in a `DrawShape`), and the ROM's shape rectangles were
  read in the host's byte order (`ObjectAreaImport` now turns them round).
  `Disasm(fn)` is a host function for reading a script the static tools
  cannot reach.  `TSliderView`, the duration bar (drawn, dragged to change
  the length, scrubbed to delete the meeting), came after.  Next: the date
  the Assistant's "tomorrow" comes to (the meeting lands today).

- **the outline list** (`views/ListView.h`, `docs/views/README.md`,
  "The outline list"): `TListView` and its thirteen natives, so the
  To Do list opens - tapping "Do" on the Assistant's "remind me to
  call Daniel" slip now shows the task in the list with its check box
  and priority.  With it the paragraph's baselines and the ROM's own
  `TParagraphView::SetBounds` (which clamps to the parent, writes the
  box to the data frame and lays the lines out again - the host's had
  been only `TView`'s), `TDataView::HandleTap`, and `FClicker`,
  `FDrawXBitmap` and `FRedoChildrenX` made callable from C++.  Next on
  that smoke run: tapping "Schedule" on a meeting slip opens the Dates
  day view, whose `LayoutMeeting` native (0x001ca1a8) and
  `TMeetingView` are NOT YET.

- **the audit of the code after virtual calls.**  Ghidra had stopped
  disassembling after a `mov lr,pc; add pc,rN,#slot` that was already
  marked a fall-through call, so the code after 60 such calls had never
  been read (`ghidra_import.fix_virtual_calls` now opens it too).  Of
  the functions it cut short, three were fine, `TFaxTool::C2StateUpdate`,
  `TP3Tool::HandlePacket`, `TSharpIRTool::NextState` and
  `GetGraphicBiasedScore` are not reconstructed at all, and the three
  `RealDoCommand`s of `TView`, `TEditView` and `TParagraphView` had
  whole cases missing - which is where the scrub being read as writing
  afterwards came from.  Those are done, and with them what they led
  to: the page and the paragraph as a drag's source and target
  (`GetDragInfo`, `GetDropData`, `Drop`, `DropMove`, `DropRemove`,
  `DropDone`, `FindDropView`), the editing commands
  (`TView::DoEditCommand`: cut, copy, paste, clear), `aeShow`'s wait
  while a modal dialog is up (`ModalSafeShow`), `TView::EndDrag`/
  `DragAndDrop`/`Drag` as
  the ROM has them with `DragBits`, the clicks on a selection
  (`HiliteClick` of both, `IconClick`, the `aeClick`/`aeTapDrag` cases),
  resizing a selection by its gray border (`TrackScale`,
  `DrawScaledViews`, `DrawScaledData`, `DiceHilited`/`AddHilited`, the
  paragraph's `aeScaleData`), and `CleanupData`.  Host bugs found on the
  way: `OffsetBoundsRef` moved `bounds` where the ROM moves `viewBounds`;
  `TView::ClickOptions` answered 0 where the ROM answers 1;
  `aeScaleData`'s four parameters are a rectangle's two words each
  (`CommandIndexRect`), not four shorts; a drop on plain background made
  a clipping, where the ROM makes one only at the screen's edge
  (`PointOnClipboard`); and the paragraph inherited `TView`'s
  `IsCompletelyHilited` (always yes) and `DeleteHilited`.

- **the shape domain**, whole: the units and the grouping of strokes,
  the key points and curves, circles and ellipses, the angle and length
  clustering (`TTrend`), the equations a shape of straight sides is
  written as and the fixed-point conjugate-gradient minimiser that
  solves them, and the snapping onto shapes already on the page - with
  `TPolygonView` and `TEditView::HandleShape` putting the result on the
  page, and `SlopeFromAngle` in `toolbox/Angles.h`;
- the word domain and the engine's side of it, the readings
  (`TWordList`), the try string, the word info frame, the word
  recogniser front, an ink-only engine and the `aeInkWord` command -
  which together are what put writing on the page;
- `AddNewParagraph`'s geometry for a word the recogniser *reads*
  (`TextBounds`, `AlignBounds`, `AlignToLineSpacing`);
- `UpdateStyleTable`, so a font drawn scaled gets its synthesised faces
  scaled with it;
- `SetInkWordFontParms`/`TInkWordGlyph::SetFontParms`, so a style run
  restyles the writing in it;
- the ink half of the join gesture - two words of writing merged into
  one;
- the area information an engine keeps per writing area
  (`DomainParameter`, `ConfigureArea`, `SetParameters`, `DomainOn`);
- the writer's recognition preferences (`ReadCursiveOptions`);
- **things put into a paragraph from outside**
  (`TParagraphView::HandleInsertItems` and the eleven-argument appender
  under it, `DoInsertItems`, `InsertItemsAtCaret`,
  `GetAppendDelimiter`), which was the piece three others were waiting
  on;
- the **caret side of `aeInkWord`**: a page whose caret is in one of its
  own paragraphs now takes the word into that paragraph;
- **`CheckAndDoSplitInk`**, a word of writing cut in two at a caret -
  and with it `OffsetToBounds` answering a character's right edge as
  well as its left.
- **`TParagraphView::HandleWord`** and everything under it - the
  Finder, `FindWordInRun`/`FindWordInParagraph`/
  `SetFinderBelowParagraph`, `AddWord`, the last-added-word geometry -
  so a recognised word goes into the paragraph it was written on, and
  `TextContainingPoint` finally finds the text under a point;
- the **third case of `aeInkWord`**, a word that starts a new line in
  the paragraph above the caret.
- **the correction information** (`recognition/CorrectInfo.h`), the list
  of what the machine remembers about the words already on a page -
  made, found, kept up to date as the text is edited, learnt from when
  a word falls off the end of it, and written to at last by
  `TEditView::HandleWord`;
- **a letter written over a letter of a word**
  (`ReplaceCharacter`/`DoReplaceSym`), the last branch of
  `FindWordInRun` and the only claim that scores 6 - and with it the
  remote-writing bracket the corrector puts round a word, and a rich
  string keeping its writing when it is dropped into a paragraph.
- **searching the text of entries** (`docs/stores/README.md`): a `text`
  or `words` query walks the compressed text object beside each entry
  rather than reading the entry, so Find now finds a note.  What is left
  of it is the word hints (`TWordHintsHandler`, so the filter in front
  of the walk is always open) and the large binaries of an entry.
- **the spelling checker** (`recognition/Spelling.h`): the session and
  its chains, whether a word is spelled right, and what it might have
  been meant to be - five kinds of change against the dictionary, two of
  them walking the trie and a table of 181 letter groups together
  (`analysis/spellmaps.py`).  With it, a double tap on a word opens the
  corrector.
- **the whole of the writing path above the engine**: the machine boots
  into the Setup assistant, walks through it to the Notepad, opens
  Names, Dates, Extras and the Preferences roll, takes writing and keeps
  it, and a double tap on a word asks for the corrector.
- **the dictionaries**, end to end: the list and the three chains a
  lookup walks (`recognition/Dictionaries.h`), the 129 lexicons built
  into the ROM opened where they lie
  (`recognition/ROMDictionaryData.h`, whose table
  `analysis/romdicts.py` recovers from the code that writes it), the
  words the locale brings with it, the Airus delete path, and the
  writer's own dictionaries - the expansions and the words the machine
  adds on their behalf (`recognition/Learning.h`).  `LookupWord` now
  answers out of the ROM's own word lists.  All thirteen of the
  dictionary and cursor natives a script uses are answered, the last of
  them being `TAirusIterator` (`recognition/AirusIterator.h`), the
  cursor a script walks a dictionary with, and the list's own
  (`AddDictionary`, `GetDictionaryData`, `SetDictionaryData`).  Two
  dictionary natives are left, each blocked on a piece of the engine
  nothing else wants: `ConvertDictionaryData` on the completions walk
  (`AEnum_FirstLast`/`AEnum_NextPrevious` under `FirstCompletion`/
  `NextCompletion`) and `GetRandomDictionaryWord` on the random word
  generator (`RandomCommonWord` over `GetDistributedWord` and the
  `charWeights` table).  The sixteen-bit walkers are the third gap, and
  no dictionary in this ROM is sixteen-bit - see
  `docs/recognition/README.md`'s "What is left of the engine".

- **the machine's own power natives** (`docs/system/README.md`): the
  battery frame and its raw twin, `BatteryLevel`, `BatteryCount`,
  `SetBatteryType`, the backlight pair and `SetRandomSeed` - all of them
  over `hal/Power.h`, which a port supplies.  Finding them turned up a
  hole in the reconstruction: `SetGrafInfo` had no case for the
  backlight (selector 5 is the driver's feature 2) and a case for a
  selector 6 the ROM has not got, so nothing could switch the light.

- **a selection restyled** (`docs/views/README.md`,
  "Restyling a range"): `ChangeStylesOfRange` is now the ROM's own -
  the range replaced by itself through `aeReplaceText`, so a restyle
  undoes - with the `fontParms`/`command` form the Styles slip sends
  (add, remove or toggle face bits, the toggle deciding on the first
  run).  The font arithmetic under it is `qd/Fonts.h`
  (`MakeCompactFont`, `SetFontParms`, `IntFontToFontParms`,
  `FamilySymToNum`, `GetFontFamilyNum`) and the script side is the new
  `views/FontNatives.cpp`, with `GetRangeText`/`ExtractTextRange`.
- **the caret from a script** and the four word scanners
  (`docs/views/README.md`, "The caret from a script"): `SetCaretInfo`,
  `ShowCaret`/`HideCaret`, `ScanNextWord`/`ScanPrevWordEnd`.

- **plugging in the native functions**, which is a measured job now:
  `tools/newton-rom/analysis/natives.py` says which of the ROM's 1326
  natives the reconstruction answers, groups what is missing by area,
  and with `--unbound --ready` picks out the ones whose ROM function is
  already reconstructed.  Three batches went in - the strokes, ink and
  try string; the popups and what a view allows to be written on it; the
  key commands; text put in, views tied and the key commands sorted;
  the colours, `StrWidth` and the protocol registry; a bitmap made and
  drawn into, and a view drawn into one; the tones, the sound settings
  and the large-binary questions; the power statistics; two sweeps of
  the thin wrappers picked out with `natives.py --sizes`; the polygon
  shapes; a class info as a script reads it - taking it from 728 to 832.  Two reconstruction bugs
  came out of the tests for them: `FMakeRichString` wrote its halfwords
  the ROM's way round, so no rich string it made ever read back as
  having ink in it; and `TRootView::SetPopup` was missing the arm that
  closes the popup that is up, without which `DismissPopup` loops for
  ever.

- **the clipboard** (`docs/views/README.md`, "The clipboard"):
  `TClipboard` and the root view's two arrays of contexts, so a drag let
  go on the background now becomes a clipping - the items' data taken
  off the source view, the picture of it kept in the clipping's `bits`,
  the label cut to fifty pixels with an ellipsis and laid out as an icon
  pinned to whichever edges of the application area it touches (and put
  back against them by `FReOrientLabelForm` when the screen turns).
  `GetClipboard`, `SetClipboard`, `ClipboardCommand` and
  `GetClipboardIcon` are answered; `TView::GetClipboardDataBits`,
  `TView::DoMoveCommand`, `PointOnClipboard`, `CheckViewBounds` and
  `OffsetBoundsRef` came with it.  The pen-tracked drag itself
  (`TView::Drag`) came later, with the audit of the code after virtual
  calls.

- **the hilite stroke** (`docs/views/README.md`, "The hilite stroke"):
  the pen held still on something and then drawn through it or round it,
  which is how the Newton is told what to select.  `TRootView::Hiliter`
  follows the pen and draws the line over a saved copy of the screen;
  `TView::AddHiliter` and `TEditView::AddHiliter` decide whether it was a
  lasso and offer it to the children, who answer with the kind of hilite
  they would take (`TContainerView::HandleHilite` promoting a child's
  whole-object claim to the container); `TParagraphView` answers all
  four of its kinds, the interesting one being `HiliteRange`, which
  walks the stroke's outline (`TUnitPublic::RoughShape`/`AsPolygon`)
  from each end for the word boundaries it runs through.  `hiliter` and
  `HiliteViewChildren` are answered.

  Two holes in the reconstruction came out of it: `TView::DoCommand` did
  not pass an unanswered command on to the parent, so nothing posted to
  a view could ever reach the root or the application (and `aeHide` and
  `aeDropChild` were not marking themselves taken); and
  `TRootView::CommonSetKeyView` asked `GetHiliteView` where the ROM asks
  `GetEnclosingEditView`, so selecting a second paragraph dropped the
  first one's selection.

- **the Intelligent Assistant's C++ side** (`docs/assist/README.md`):
  the whole of the ROM file at 0x00084064-0x000871d0 - the class
  hierarchy a sentence is matched against (`ISATest` and the six
  functions over it, `GetClasses` picking one class per word out of what
  it might mean), the task templates (`RegTaskTemplate`,
  `GetRelevantTemplates`, `FillPreconditions`, `AddEntry`) and the
  string tidying a sentence goes through (`GenerateSubstrings`, which
  makes every run of consecutive words so that a phrase of several is
  found in the lexicon at all).  `GetRelevantTemplates(@8.person)` now
  answers `["schedule", "find", "mail", "fax", "call"]` - the five
  things the machine knows how to do to a person.

  NOT YET: the lexicon's own trie (`TrieAdd`, `DynaTrieDelete` over
  `gDynaTrie`), which sits on top of the Airus engine (that engine
  itself is reconstructed, `docs/recognition/README.md`), so a
  registered template's words are not indexed and nothing finds it by
  writing one of them.

- **the text engine, from the bottom** (`docs/text/README.md`): the
  Newton's other text system - the document engine behind protoTXView,
  1800 symbols of its own - started at its foundation, `text/TXArray.h`:
  the growable array in a relocatable handle whose `chunk` is the whole
  memory policy, the array sorted by a leading long, and `TXRanges`,
  which records a division of the text by storing only the end of each
  range and answers `OffsetToRangeIndex` and `SectRanges` over it.  That
  one representation is how every division - style runs, lines,
  paragraphs - is kept, so it is what the rest stands on.  Then the
  attributes a run points at (`text/TXAttributes.h`) and the character
  storage itself (`text/TXChars.h`): the text in chunks of at most 512
  characters, the three ways `Replace` tries to get text in, and the
  running-together of chunks that keeps an edited document from ending
  up made of crumbs.  Then the byte streams under all of it
  (`text/TXStream.h`): `TXStream` and its `ReadBytes`/`WriteBytes`, the
  handle stream, the binary stream with its slack, the temporary stream
  factory, and the chunk table written out and read back
  (`WriteChunksRanges`/`ReadChunksRanges`) - which is what a text
  descriptor needs to name a stream at either end.

  Then the rulers (`text/TXRuler.h`): `TXTab` and the sorted
  `TXTabsArray`, `TXBasicRuler` and `TXAdvancedRuler` over the attribute
  object, the blanks and tab widths a line is laid out with, the line
  spacing, and the ruler frame a script sees.  Then the object ranges
  (`text/TXObjectRange.h`), where the rulers and the styles meet the
  text: which run of characters points at which attribute object, the
  sharing of equal objects and the running-together of neighbours that
  hold one, `TXObjectIterator` and the six-slot pool of shared objects.

  NOT YET in the streams: the factory's large-binary arm (it wants
  `FLBAllocCompressed` and large binaries, which are not reconstructed;
  it answers `kError_No_Memory` as the ROM's own does when nothing came
  of it).  NOT YET in the rulers: `TXRulerRange` (the rulers a
  document's paragraphs actually point at, which wants the runs) and the
  ruler's user interface (`TXRulerUI` and its three bars).  Above them,
  nothing yet.  The next piece is the runs themselves - `TXRun` (the
  attribute object a piece of text points at, with `TXTextRun` and
  `TXGraphicsRun` under it), `TXRunRange` and `TXRulerRange` over the
  object ranges, and `TXStyledText`, which holds the characters and the
  two ranges together.  Then `Textension`, the formatter and the lines,
  and `TXView` with its forty-one `FTX...` natives.

### Also recorded as done then

- The Intelligent Assistant parses and acts (`docs/assist/README.md`):
  the lexicon over the ROM's trie and a run-time one, the phrase
  generator, the Names-file heuristics and `ParseUtter`/`IaAtWork`;
  `src/host/demo/assist.ns` asks "call Daniel" and the Call slip opens.
  Every Assistant native is answered (natives.py).

- The modal dialogs are done (`docs/views/README.md`, "Modal dialogs",
  and `docs/newt/README.md`, "Forks"): `FilterDialog`, `ModalDialog`
  (the newt world forks - `TForkWorld::Fork` now really starts a task -
  and the asking script waits on a `TPseudoSyncState`),
  `ExitModalDialog`, and the unnamed `ForkScript`/`YieldToFork`.
  `src/host/demo/modal.ns` asks `ModalConfirm` and taps OK.  Finding it
  needed a fix below everything: `TULockingSemaphore::Release` waited
  where the ROM does not (`kNoWaitOnBlock`), so the first release that
  had to wake another task hung for good.  Still NOT YET on this path:
  `DoPopup`'s modal `canonicalPopup`, and the task stack limits a fork's
  globals would record (`GetTaskStackInfo`).

## The natives as they stood when the thin wrappers were finished

### What was left of the natives, and why (then)



The thin wrappers are done.  What `natives.py --unbound` still lists is

463 natives, and they are not a long tail of small jobs: nine out of ten

of them are the script-facing face of a subsystem that has no

reconstruction behind it at all.  Binding one of those means writing the

subsystem, not the wrapper.



| how many | what is under it |

|---|---|

| 145 | communications: endpoints, CCL, AppleTalk, IR, NTK, the desktop connection |

|  47 | the Intelligent Assistant: its lexicon and the sentence-level functions |

|  46 | the books and newspaper system |

|  38 | the text engine (TXView/TXFrames: styled documents with rulers) |

|  38 | the Rosetta handwriting engine: letters, training and reading |

|  36 | the test agent and the debug hooks |

|  35 | the package manager and the card |

|  12 | sound channels (the sound server) |

|   6 | the text engine's ranges and the book reader's HiliteBlock |

|   4 | large binaries on a store, and store passwords |

|  55 | everything else, a handful each |



Regenerate that table at any time with `natives.py --unbound --csv`, and

find the cheapest work inside a group with `--sizes build/MP2x00US`.



## The Rosetta engine, as it was reconstructed

**The handwriting engine has been started.**  `TRosRecognizer`, the

`TWRecognizer` implementation the ROM plugs its engine in through, is

reconstructed (`recognition/RosRecognizer.h`), and the fifteen calls it

makes into the engine are declared as an explicit seam

(`recognition/Rosetta.h`) with no bodies yet.  The engine below is

ParaGraph's Calligrapher: about two hundred kilobytes in six layers,

mapped out in `docs/recognition/README.md` under "The Rosetta engine",

which also says what to do next and in what order.  Level 1 is

finished, and so are the geometry the engine measures in

(`toolbox/FixedGeometry.h`) and its strokes and stroke lists

(`recognition/RosStrokes.h`, level 5).



**Level 3 has been opened at its state block.**  The word recogniser

keeps everything about a piece of writing in one flat 0x208-byte block

that every layer reaches into at fixed offsets, so the block had to be

named before anything above or below it could be written, and

`recognition/WordRecog.h` now names it as far as the evidence goes,

with its whole life: made, allocated, suspended, resumed, reset,

cleared and destroyed, the run of measurements saved and put back, the

grammar context picked by name, the cap height learnt from a word, the

readings handed back, and the four tests that decide whether a stroke

has to be cut in two before it is read (`WordRecogStrokeType`,

`IsStrokeTooWide`, `StrokeIntersectsTwoVerticalStrokes`,

`StrokeNeedsFragmenting`), and `WordRecogAddStroke2` - the baseline of

a closed word and the run learnt from every stroke, which is where the

nine Gaussians turned up.  What is left of level 3 is

`WordRecogAddStroke` itself (eight kilobytes) and the segment side.  **Level 2's life is reconstructed** with it

(`recognition/Rosetta.h`): waking, quietening and sleeping over the one

`gWordRecog`, the working values, the baseline, the character set and

what the engine is told to stop doing.  What is left of level 2 is

`RosettaSetArea` and the three passes a classify is made of.



**The engine wakes.**  `analysis/bigrammar.py` generates

`src/recognition/ROMGrammar.cpp` - the eight bigram grammars a field

asks for by name, each a list of *kinds of word* (a lexicon out of

`gROMDictionaryData`, a score of its own, and a score for every kind

that may follow it), written out in `docs/recognition/grammar.md` - so

`RosettaInitialize` now makes a word recogniser that knows the eight

grammars and the 166 characters it may answer.  What is missing is

*reading*, and it is a subsystem of its own rather than a piece of

work: `docs/recognition/bpnet.md` inventories it.  The bottom of it - the

classifier net, its trained tables, its life and `BPNetEvaluate` - is

reconstructed (`recognition/BPNet.h`, `analysis/bpnet.py`), and that

page has the assembly it came out of and the three numbers the net

records about itself that the reconstruction is checked against.  The

0x03500000 the routine adds to its weight pointer turned out to be the

whole ROM mapped a second time *uncached*

(`g8MegContinuousTableStart`, ROM 0x100), so that streaming 91KB of

weights does not flush the StrongARM's data cache.



**The patternizers are done** (`recognition/NetPattern.h`): the

little class system they are written in, the composite that holds one

per input group, and the five scalars.  That established what the

classifier is actually shown - the net's 384 inputs are a 14x14

picture of the writing (196), a 20x9 grid of where the pen went (180),

the aspect ratio (1) and the stroke count (7).  `ImageSplatLimited` is done too, over the

engine's own renderer (`recognition/Render.h`, `analysis/render.py`),

which anti-aliases by drawing at four times the size into a one-bit

bitmap and counting the set sub-pixels through a table.  `StrokePUD` is done as

well, so **all seven patternizers are reconstructed** and a stroke

list now reaches all 384 of the classifier's inputs in one call

(`test_NetPattern` does exactly that and then runs the net).



**And the engine reads.**  `CharBox` (`recognition/CharBox.h`), the

boxed-character recogniser, is the piece that joins the classifier to

the character codes: a recogniser over a rectangle, up to six strokes

put into it, and `CharBoxNetEvaluate` turning the net's 134 outputs

into a probability for each of the 256 codes - nothing for a code the

area will not have, the node's own output for a code that stands for

one shape, and the *product* of two nodes for a code that is really two

characters (166 of the US ROM's codes are legal and 54 of those are

compound).  `test_CharBox` draws an upright stroke crossed by a level

one and gets back `+` (0xf100), `t` (0xe500) and `T` (0x0100) and

nothing else, which is the reconstruction reading handwriting for the

first time; `docs/curiosities.md` has it.  `CharBoxEvaluate` - the

scores and the geometry penalties - is NOT YET, because it wants the

segment layer.



**The segment layer is begun** (`recognition/Segment.h`): what a

`RosSegment` is - a stroke list, its box, whether any stroke in it is a

dot, and how big the smallest of them is - and the five measurements

the cutting is made of: `SegmentDot` (small in *both* directions),

`SegmentAspect`, `SegmentOverlap` (the mean of the two fractions of the

line two boxes share), `SegmentStrokeMinDistance` (which two points of

two strokes come nearest, searched by |dx|+|dy| and only then measured

properly) and the pair `SegmentCrossed`/`SegmentNonTailLinked`, which

say whether that nearest approach is in the middle of both strokes or

at their ends - a t against a V.  The second of those two carries a ROM

bug: it tests two of the four clauses its question comes to and uses

the wrong stroke's margin in one of them, so the end of a long stroke

touching the middle of a short one is missed.  Kept and demonstrated in

`test_Segment`.  `SegmentSetStrokes` needed the stroke joiners, so

`StrokesAdjoin`, `StrokeJoin` and `SLJoinFragments` are in

`recognition/RosStrokes.h` now.



**And the first pass of the cutting is done too**: `SegmentChars`

works the two widths out of the writing's height (a letter is half of

it, two strokes touch within a tenth of it, each capped at two and a

half times what the nominal 18.85 pixels would give) and

`SegmentStroke` runs over every stroke, deciding whether it and the one

before it are part of one letter - three thresholds on how much of the

line they share, the lower two needing `SegmentCrossed` or

`SegmentNonTailLinked` as well - and whether a cut may go in front of

it.  `SegmentMultiStrokeMinDistance` and

`SegmentMultiStrokeMinDistBoundX` look **three** strokes back, because

a letter is often written in pieces that are not consecutive, and one

forward for the case where the writer went back to dot an i.

`rosCI`'s `fMinCharWidth`, `fCharWidthFraction`, `fReachFraction` and

the four overlap thresholds are named for all this.



`SegmentSetStrokeOverlaps` is done as well - a segment's strokes told

how much of the line each shares with the one before it *now that the

segment has them in its own order*, the first measured against the last

stroke of the segment before it.



**And the second pass is done: the segment layer cuts writing into

letters.**  `SegmentMakeSegments` is incremental - called once per

stroke and once more at the end, keeping its working-out in the

0x44-byte `SegState` that `SegmentQuiesce` gives back - and ends a

piece for one of three reasons: the first pass marked the stroke, the

aspect ratio passed 1.5 (or 1.75 when a dot has already widened the

box), or the piece has more than five strokes (six with

`FragmentLigatures`).  A cut may not land in the middle of a run of

linked strokes, so it walks back to one it may land on; failing that it

cuts anyway and rewrites the links, which is the engine admitting that

a run it thought was one letter cannot be.



**What it hands up is a lattice, not a partition**: for a piece it

emits every grouping the links allow - the first stroke, the first two,

the first three, then the same from the second stroke - so three

strokes it cannot tell apart come back as six segments, for the layer

above to score.  `test_Segment` drives the whole thing: two x's written

as four crossing strokes come back as exactly two segments, and three

upright strokes five pixels apart as all six groupings.  One thing is

transcribed rather than understood - the per-stroke `fField24`, which

chooses between the lattice and one grouping for the whole piece - and

it is `WordRecogAddStroke` that decides what it is.



`SegmentSetWordSpacing` is done too - the writer's spacing slider (1 to

9, five in the middle) turned into the factor the layer weighs gaps by,

its natural logarithm (taken in double precision, the only floating

point in the engine, because the layers above add it) and the threshold

interpolated between `Min`/`Mid`/`MaxSegOnlyThreshold`.  It carries a

ROM bug worth reading: the constant above the middle setting is

`0x170000` where `0x17000` was surely meant, so the top half of the

slider runs 6.75, 12.5, 18.25, 24 where the bottom half runs 0.32 to

1.00.  `docs/curiosities.md` has it.



The word recogniser's own way into the classifier is done as well -

`WordRecogNetEvaluate`/`WordRecogNetSetInputs`, the twins of the

`CharBox` pair, keeping the patternizer on the recogniser because a

word is read one candidate letter at a time.  `test_WordRecog` puts the

same writing through them that `test_CharBox` puts through the other

path and gets the same three answers.



The grammar's own allocation is done as well - `BiGrammarNew`,

`BiGrammarCreate`, `BiGSliceNew`, `BiGSliceDestroy` and a real

`BiGrammarDestroy`.  Both a grammar and a slice keep their arrays

behind the struct in the same block, which is what makes each of them

one allocation and one `DisposPtr`.  Reading them settled two fields:

a slice's `+0x1c`/`+0x20` are its live count of following kinds and the

room it has for them (equal in the ROM's tables only because those are

full), and `+0x2c` is what a slice is *made* with, 0xff, so the nine

`LexicalSymbols` kinds carrying nought and `wordlike` carrying one

mean something.  `BiGrammarCreate` takes a name and never stores it, so

a grammar the engine builds for a field is nameless.



**And `RosettaSetArea` is done**, with the grammar machinery under it:

`BiGSliceCreate`, `BiGrammarAddSlice` (unnamed in the ROM, inside

`BiGrammarModifyContext`), `BiGrammarClone` and

`BiGrammarModifyContext`.  Reading them turned up what a grammar's

scores actually are - **negative natural logarithms of probabilities

scaled by five hundred** - which is why the engine adds everywhere and

why `ArProbDecodeLu`/`ArProbEncodeLu1`/`ArProbEncodeLu2` (now generated

into `ArProbTables.cpp`) exist at all.  `docs/curiosities.md` has it.



So a field's configuration now becomes a grammar: eight flag bits pick

one of the ROM's seven special grammars, anything else gets the General

grammar narrowed by `BiGrammarModifyContext` (nine tenths of the

probability to the kinds the field wants, the rest to everything else,

and the likeliest brought down to nought), every slice's dictionary

index becomes the data itself, and the field's own symbol set narrows

`RosCI->fLegalUse`.  `test_Rosetta` drives all four paths.



A ROM bug kept: `BiGrammarClone` copies the shorts at +0x08, +0x0a and

+0x0c but not the one at +0x0e, and `BiGSliceNew` does not clear it, so

a cloned slice's `fField0e` is whatever was in the heap.  It is nought

in all 46 of the ROM's own slices.



**`WordRecogAnalyzeWord` and `CharGetAvgBoxBHW` are done**, which is

the top of the reading path.  A word is measured - the mean base over

the segments that are more than a dot, the mean height and width over

the ones big enough to count, and the tallest and widest raised to what

the word's overall shape suggests - and three of the four lengths the

engine keeps about the writer's hand are moved an eighth of the way

towards it, but only when the word is within half to twice what it

already believed, and then held to between half and twice their

nominal.  Then every candidate letter in the lattice goes through

`WordRecogNetEvaluate` and on to the search with a confidence worked

out from how much of the line its strokes share.  `WordRecogEndWord`

closes the word.



**The search's readings are done** (`recognition/WordTails.h`): a

reading is a backwards linked list of single characters, reference

counted so the dozens of partial readings the search holds at once

share their ends, named by a 16-bit reference whose bits are the table

and the slot.  `WordTailBlockAllocate`, `AddRef`/`DeleteRef`, the two

`Sprint`s, `WordTailCompare` and the word-list pool

(`WordListFreeAll`/`DeleteRef`/`Sprint`) are all real, and

`docs/curiosities.md` has the idea.  A ROM bug kept: `AddRef` does not

answer early for the empty tail where `DeleteRef` does.



**The search's state and its life are done** (`recognition/Search.h`):

`SearchAllocateGlobals`/`DeallocateGlobals`, `SearchAllocateReturnCache`,

`SearchBeginWord`, `SearchEndWord`, `GCBestNodes` and

`SearchCheckHashHit`.  Thirty-seven columns, one per stroke of the

longest word plus one to start from, each holding up to `MaxBestNodes`

(27) partial readings; `SearchBeginWord` puts one node in the first

column holding the empty reading that every path grows from.

`SearchCheckHashHit` turned out to be an **easter egg** - write one of

eight words three times in a row and the recogniser answers the

recognition team's names and addresses instead; `docs/curiosities.md`

has it, and `analysis/romtable.py` grew a `strN` type for its two

tables.



`SearchProcessSegment` is done too, with `ShiftNetValues` and

`GetBestPath`: the classifier's probabilities and `CharModifyProbs`'s

turned into the two score arrays the step reads, the columns moved

along (they are a **ring** - the pointers rotate, nothing is copied),

and the try string copied out.  `rosCI`'s `fNetScoreWeight` (four

fifths, what the classifier's opinion is worth against everything else)

is named.



**The search is done.**  `SearchDoVStepFromNode`, the innermost thing

the engine does, is reconstructed: one reading grown by one letter,

every way it can be - every kind of word the grammar allows after it,

every character the lexicon allows next, and every case of each.  With

it `LELangNodeNumOut` and the `LE` node formats

(`recognition/LELang.h`: a run lexicon and a chained one, the

variable-width offsets of `AckNodeSizeTab`), and the capitals model the

step charges through - `RosCommonInfo::fCapCostUpper`/`fCapCostLower`/

`fCapCostOther`, twelve contexts each, and `BiGSlice::fCapExtraUpper`/

`fCapExtraLower`/`fCapCostUpper`/`fCapCostLower` for a kind of word

that has opinions of its own.  `test_Search` now drives the whole

search over the ROM's own lexicons and gets a letter back.



**`GeoContextPenalty` is done too**, with `GeoContextAux1`,

`GeoContextAux2` and the cache (`recognition/GeoContext.h`): what the

geometry between two adjacent letters costs, which is the part that

tells `rn` from `m`.  The engine's nominal drawing of a character is

sixteen numbers in `rosCharParams` (now all generated and named: its

bottom, height and width, the room it wants either side, its smallest

stroke written in one stroke and in more, and what each of those is

worth), and the two observed boxes are brought to a common size and

place, fitted by least squares and reduced to nine residuals which go

through a symmetric nine-by-nine matrix as a quadratic form - a

Mahalanobis distance.  The step charges it at **a quarter weight** when

the letter before is in another word or there is no letter before at

all, and in full within a word.  `docs/curiosities.md` has the whole

story.



**The lexical search is now complete**: nothing in it is NOT YET.



`SearchDoViterbStep`, `RegisterNewPath`, `StoreFinalPaths`,

`CapHackDetermineContext`, `SearchFindBest`,

`SearchSegwordRememberNBest`, `SearchBestWords` and `SearchSendWords`

are all done, so a reading that has been grown knows where to go, when

it turns into text, and how it comes back out.  The beam is kept

deliberately varied: `SearchColumn::fClassCounts` and

`BiGrammar::fClassLimits` limit how many readings of each kind of word

a column may hold, and `RegisterNewPath` prefers to evict one that is

over its quota rather than simply the worst.



**`CharModifyProbs` is done** - what leans the classifier's answer with

where and how big the piece of writing was.  Two of its four

adjustments are nought in the shipped ROM; what is left is the capitals

hack and a Gaussian height model over `CharHeight`'s trained means and

spreads, worked out with no exponential because a score in this engine

is already a logarithm.  `rosCI`'s `fStrokeCountWeight`,

`fCapCaseWeight`, `fHeightSpread`, `fShapeWeight` and `fFragmentWeight`

are named for it.



### Done: the engine reads, and writing becomes text



`WordRecogAddStroke` (the driver: a stroke into the word, the word

spacing asked three ways, ligatures cut and each piece taken in by a

recursive call, the word closed when it is full) and the classify

passes (`RosettaClassifySetup`/`Analyze`/`Cleanup`/`RosettaClassify`,

`RosettaCheckWords`, the boxed-letter path `RosICBX`) are real, so

**nothing in the Rosetta engine is NOT YET** any more.  The feature

extraction once thought to be under it (`low_type`/`EXTR`, 556 KB) is

not Rosetta's: the call graph (`analysis/callgraph.py ...

RosettaClassify --through-done`) shows Rosetta reaches none of it - its

features are the four patternizer groups, which were done already.



`test_Reading` draws letters with a synthetic pen and checks the engine

reads eight words ("to", "tin" and "ton" come back first, the others

within the first two).  Four bugs in the reconstruction came out of

running it for real - two host-size mistakes (arrays of pointers and of

`ULong` sized at four bytes: `WordRecogAllocate`, the `LELTranCache`),

`RenderLine` missing the second coordinate's step back (the decompiler

had dropped it; it wrote one byte into the next heap block's header),

and `StrokeDestroy` not answering early for nil as the ROM does.  The

debugging aids that found them stay in `test_Reading.cpp`: a crash

handler that prints a symbolised stack (dbghelp) and a heap walker

(`ROSETTA_HEAPCHECK=1`).



The host OS registers `TRosRecognizer` now (`TNotebook::InitToolbox`,

`HostBootNewtWorld`), and `TEditView` answers `aeWord`: the command's

case in `RealDoCommand`, `HandleWordUnit`, `RemoveInk`, and

`HandleWord`'s remote-writing branch - on by default, which sends a

written word to the caret: into the caret's paragraph (through

`InsertItemsAtCaret`, a space in front unless it is a letter written

into the middle of a word), onto the end of the text under a caret on

the page itself, or a paragraph of its own.

### Listed as next at the time, done since

- A double tap on a read word opens the corrector with the engine's

  other readings and the spelling checker's, and picking one replaces

  the word (`src/host/demo/correct.ns`).  There is no training to do:

  the MP2x00's engine learns only through the dictionaries

  (`recognition/Learning.h`), which is done.

- **The shape domain**, so a drawn circle or line is cleaned up rather

  than read as a letter.

- The ink demo (`ink.ns`) now gets its writing *read*: to keep ink, a

  page has to ask for ink (`doInkWordRecognition`) or the writing has

  to be unreadable.



