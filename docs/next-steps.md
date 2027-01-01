# Where to pick up

A standing note for whoever (or whatever) comes back to this next: where
the tree stands, what is open, what the candidates for the next piece of
work are, and the working notes that keep being needed.  Keep it short:
when a piece of work is finished, record it in `docs/work-log.md` (newest
first) and in its subsystem's page under `docs/`, and take it out of
here - this file says what is *not* done.  The history of how things got
here, the plans of finished work and the host and ROM bugs found along
the way are all in `docs/work-log.md`.

## State at 2026-10-15

- The full `ctest`: 490 of 490 (several agents work in parallel, each
  building in its own directory under `tmp/`).
- The OS boots from the reconstructed data by default
  (`<build>/romsrc-objects.bin`, from the committed `romsrc/`); `--rom` is
  only for cross-checks, and nothing reads the ROM image at run time.
  A configure with no ROM image builds, boots and runs every test that
  does not compare against the ROM.
- **`romsrc/` is all source and text**: no binary file is left in it, and
  no function is kept as bytecode (`docs/rom-free/README.md`, "Every
  binary as text"; `docs/work-log.md`, 2026-10-15).  What is left of that
  work is under "Open", "romsrc".
- `analysis/coverage.py build/MP2x00US --check`: 19312 citations, 0 bad;
  13336 of 16671 functions (80.0%).
- `analysis/natives.py --unbound`: 1284 of 1326 natives answered (96.8%).
  Left: comms 38 (AppleTalk and NBP, the online services and eWorld's
  `EW*`, the TV remote), intl 4 (the AppleTalk zones).
- `analysis/notyet.py` lists the NOT YET markers that name something
  already defined; the sweeps of 2026-10-01 left only genuine gaps
  (below) and performance paths.
- **Linux** builds and runs with the system compiler
  (`-DCMAKE_CXX_COMPILER=clang++`): all 398 ctests pass on Ubuntu 22.04
  under WSL 2 (2026-10-01, clang 14, X11 and OpenSSL, no ALSA);
  `docs/host-lp64.md`, which says how to build there.  A package
  dropped onto the X11 window is installed (XDND, ctest
  `host.NewtonWindowDrop`), `whichfunction.py` reads ELF, and
  `stacksample.py`/`profile.py` work there by newton sampling itself
  (`tools/host/linuxsample.py`); ALSA builds and plays through WSLg's
  PulseAudio (`docs/host-lp64.md`).
- **macOS** runs newton as Newton.app - the Cocoa window, audio queues,
  IOKit's battery, a fat binary if asked for, signed ad hoc
  (`docs/host-macos.md`, 2026-10-17).  Open there: ipps:// without
  OpenSSL (Apple's TLS), the `dns_sd.h` printer browse, ending a deleted
  task's thread, Core Text for the host's fonts, Mach-O in
  `whichfunction.py`.
- **The reMarkable Paper Pro** runs newton from AppLoad at 2x
  (`docs/host-remarkable.md`); on the Paper Pro Move newton drives the panel
  itself, without ghosts, and the tablet sleeps when the Newton does
  (2026-12-17: "The panel without AppLoad"; `docs/host-lock-screen.md`, "Sleep").  Open there: the front light stays on while the Move sleeps (seen by the owner, 2026-12-17: newton should turn it off on sleeping and back on waking); ink latency (the
  reconstructed inker's ~50 ms cadence; a video from the owner for the
  panel's share), and the HiDPI shadow
  (`docs/host-hidpi.md`) - the owner to decide before any of it is built.

## In progress

### Internet mail (2026-12-04, branch email_transport)

The Mail transport sends through the In/Out Box over SMTP with TLS
(`docs/comms/mail.md`; ctests `comms.HostMail*`, `host.NewtonMail`, `host.NewtonMailPaper`).
Left:

- **Logins not made yet:** the account slip offers External (a TLS client
  certificate), Kerberos 5 (GSSAPI) and NTLM, which Test refuses as not
  available.
- **Comcast's login** was refused on the Move ("535 5.7.0
  ...authentication rejected"). On 2026-12-05, on the Linux desktop, the
  Test window passed with the same account: smtp.comcast.net 465 TLS and
  POP mail.comcast.net 995 TLS both took the login. So the password typed
  on the Move was most likely wrong. Next: install this build on the Move
  (as newton-test, after asking) and test it there.
- **POP on the Move**: sending and receiving were tried with the owner's
  Comcast account on the Linux desktop (2026-12-12, 25 messages received);
  the Move is next.
- **Several messages over one connection** worked with the owner's Comcast
  account (2026-12-13, as did Stop). Each takes about 7 seconds there, nearly
  all of it the server's, which does not offer PIPELINING; Gmail takes 1 to
  2. Left as it is.
- **The Notepad's Email page**, and a message put away as one, were tried by
  the owner on the desktop (2026-12-13). Print and Fax leave its To, From, CC
  and Subject lines out.
- **Gmail** (IMAP and SMTP) worked with the owner's account on the desktop
  (2026-12-13); the Move is next.
- **Not tested:** a message over 512 KB (POP's `TOP`; `fakemail.py --no-top`
  for a server without it).
- **Tried against the owner's real accounts on the Move**, by hand only.
- **The ESP32 build** with the mail files is not yet built for a board: its
  source list is regenerated (2026-12-13) and holds everything the listed
  sources ask for, checked against the desktop build's symbols (`tools/tdeck/idf_check.py`). It
  has no TLS there: whether the mail is worth its flash on a board is open.
- **The release workflow's reMarkable build with TLS**
  (`.github/workflows/release.yml`, 2026-12-13): its steps were run by hand;
  its first run on GitHub is still to be seen.
- The Assistant's "mail Bob" task makes a `'mailText` item. The transport
  takes `'text` data only; whether that task reaches it is not yet tried.

### Left of host fonts (merged 2026-10-10, off unless asked for)

The host's own fonts offered beside the ROM's, drawn by the host's
rasteriser (`docs/qd/host-fonts.md`): off unless asked for (the Host
panel's "More fonts from the host", `NEWTON_HOST_FONTS`).  Done: the
engine (`qd/HostFontEngine.cpp`, ctest `qd.HostFonts`) and the Windows
provider over GDI (ctest `host.NewtonHostFonts`), the Host panel's font
chooser (ctest `host.NewtonHostFontChooser`).  Left: Linux (fontconfig + FreeType) and reMarkable
(FreeType) providers; printing tried; anti-aliased text, later, by the
owner's wish - the design leaves room for it (that doc says how).

### Left of colour (merged 2026-10-04, behind `--colour`)

The ROM's colour API drawn in colour on an eight-bit palette screen
(`docs/qd/colour.md`): off unless newton is started with `--colour`; the
Host panel then offers "Colour screen (next start)".  Left (that doc's
"Open"): the windows and the reMarkable's colour panel not yet seen in
colour; Newt's Cape's JPEG converter makes no eight-bit pictures (Gestalt's
screenDepth); four-bit offscreen maps from colour tables.

### Left of the drawing performance work (merged 2026-10-03)

Branch `perf/drawing` (`docs/work-log.md`, 2026-10-03; the numbers in
`docs/qd/README.md`, "Drawing speed", and `docs/host-remarkable.md`,
"Drawing speed on the tablet" and "Only what changed"): the blitter a byte
at a time, `DrawLine` a rectangle a run, natives found by hash, the
FindOffset cache, DrawArc's regions, and on the reMarkable only the
changed rectangles sent.  A Notepad redraw at 810x1080 on the tablet 33 ms
-> 4.8 ms; 42% less area to the panel in the owner's use.  Measure with
`demo/redrawbench.ns` (raise `rbRounds` to 10000 for steady numbers on
Windows) and profile with `tools/host/profile.py --walk`, or on the tablet
with `tools/remarkable/rmsample.c` (`tools/remarkable/README.md`).  Left:
- the pen's latency on the tablet: about 50 ms a stroke, the
  reconstructed inker's own pace, not the drawing;
- the window's `PaintRect` (a pixel at a time at the scale) and the
  display driver's gray conversion (18% of a redraw on the A53);
- `host.NewtonAlignPen.restart` fails in a RelWithDebInfo build (on main
  before the merge too); `host.NewtonATASupport.pull` and
  `armcpu.NewtHack` are intermittent (timing; NewtHack taps a random game
  map at fixed times).

### Left of the 64-bit NewtonScript flavour (merged 2026-10-02)

`newton64` (`NEWTON_NS64`, `docs/frames/64bit.md`) is in main; what it
does not do yet:

- **Wide integers on disk and on the wire** (the study's S6): every
  format stays 32-bit and a wider value is narrowed to the device's 30
  bits where it crosses, so a time, id or count a script stores comes
  back wrapped.  The owner may want full 64-bit persistence later (a
  wide soup key type, an NSOF/store encoding for wide integers, readable
  only by newton64).
- **Objects over 16 MB** (S5): one constant, but the frames heap is 4 MB.
- **The 397 narrowings left on Windows' 32-bit `long`**
  (`analysis/ns64narrowing.py`), all small by contract; a new `long x =
  RINT(...)` should be a `Long`.
- **Third-party scripts that store `TimeInSeconds()`** and compare it with a
  live one see the wrapped value (the ROM's own alarm queue is handled:
  `HostWidenTimeInSeconds`); the Clock's timer slip shows nothing left for
  a timer running across a restart.

## Waiting on the owner

Nothing at present.

## Open


### The ROM's calls against ours: the flags to review (2026-12-16)

`analysis/callcheck.py build/MP2x00US` compares 13844 reconstructed
functions' calls with the ROM's, callee by callee, and reports 2013 whose
call lists agree at least 60% but differ somewhere, 965 of them with a
difference not marked as harmless (2026-12-17).  It finds the Newton Press
bug (`CorrectAnyBadStyleRuns`: Throw 1/2) when run on the code before its
fix.  The throw and error flags, nearly everything at 0.86 and above, and
the likeliest below it have been read (the work log says what was wrong).
Below 0.80, and under 60% (`--near 0`), the functions that lack a call of
the ROM's about an error, a lock, a disposal or a message have been read;
the rest there have not (about 1,450, most in recognition, stores, comms
and views).  Each harmless kind found is worth teaching the tool; the
commonest left is one call of ours that the ROM writes out in each branch
(`TRootView::RealDoCommand`).

### The reMarkable's pen and scroll arrows (2026-11-29, branch hwr_changes)

Found in a user's logs and pen recordings from a Paper Pro Move
(`docs/host-remarkable.md`, "The Paper Pro Move"; the fix the branch does
hold is in `docs/work-log.md`, 2026-11-29).  None of these is fixed:

- **The pen's map is lost and goes wrong** (`remarkable/PenFit.h`).
  `Solve`'s determinant test is relative to the distance from the top left
  corner, so small writing low on the page cannot be fitted: the map is
  dropped without a word in the log and AppLoad's bunched points are the pen
  (67% of simulated strokes of 24-pixel letters near the bottom of a Paper
  Pro).  Late AppLoad points within the 24-pixel tolerance bend it:
  one map learnt on the Move put points 100 pixels out on average.  In one
  session of 894 strokes it was learnt 47 times and logged as dropped 3.
  To do: the identity when the framebuffer is the panel's own size (AppLoad
  then shows it 1:1); otherwise sums taken about the points' centre, the last
  good map kept when a fit fails, a sheared map refused.
- **Stalls in the pen**: 41% to 62% of the moving strokes, a session, have a
  gap of 45 ms or more, often with a bunch of points after it.  Suspected,
  not proven: the pen overlay sends AppLoad an update for nearly every pen
  event (14,400 in 131 s) with a blocking `send`.  To do: join the overlay's rectangles, then measure; the
  device's own timestamps after that.  (Smoothed by hand the same strokes
  read no better in Printing: this is for the feel of the ink, which the user
  finds sluggish.)  Positions are also rounded to a panel pixel
  (`QTFBPanel::ReadPen`), and at 1024 pixels and more the tablet driver
  reads half a pixel (`RawPerPixel`).
- **Palm rejection** (2026-12-04): `PalmGuard.h` and the finger count
  corrected from the touch device - tried on the Move and working (palms
  kept out, finger taps move the caret; `docs/host-remarkable.md`, "Palm
  rejection").  Only on the Move so far: the Paper Pro's touch sizes are
  not measured (`tools/host/rmtouch.py` would show them).  In
  the same day's last session the map was learnt badly again (x = 1.1841 u
  ... - 25.4, then dropped and relearnt 36 pixels out in x) - the item
  above, now seen on the Move with the framebuffer the panel's own size
  (954 x 1696).  Done the same day, also untried on the tablet: there the
  map is now the identity from the start and kept (`PenFit::SetIdentity`;
  three pairs in a row off by more than 24 pixels go back to learning;
  `NEWTON_RM_PEN_LEARN=1` learns it anyway).  The Paper Pro at its own
  1620 x 2160 gets the same; other framebuffer sizes still learn, with the
  faults listed above.
- **The button bar's scroll arrows run on**: a tap on them held 130 ms scrolls
  two pages, 250 ms three, 500 ms five (30 and 70 ms one), so a new note's
  top goes past the top of the screen.  At 320 x 480 and on the ROM image
  too: the ROM's loop has no pacing of its own (`upButton`, `downButton`,
  `romsrc/objects/shared/frames.ns`), as `abstractArrow`'s had not (paced
  2026-10-25).  To do: the same pacing, a DEVIATION, and a ctest.
- **An image larger than the panel** (330 x 568 at 3x on 954 x 1696) is shrunk
  by AppLoad, blurred, with blank rows at the top and bottom.  newton only
  logs it.
- **AppLoad's drag down from the top centre** did not close newton on the
  Move, with the Marker or a finger (software 3.29.1.0); the cause is not
  known.
- **"the machine has not run a task for 10 seconds"** is logged while newton
  is merely idle.

### "The machine has not run a task for 10 seconds" while idle (seen 2026-12-04)

On the reMarkable the host's watchdog writes this, with a dump of every
task, again and again while newton simply sits idle (39 times in each
session's `newton.log` on 2026-12-04; every task waiting, the idle task
holding the baton).  Harmless, but it buries the log: worth telling an
idle machine from a stuck one before reporting.

### Four ctests that fail on main under Linux (seen 2026-12-04)

Run alone, on main (758d4e62) as on hwr_changes, with the same Linux
build: `packages.PackageManager` (a segfault before any output),
`host.NewtonPhoneCall`, `host.NewtonHostPrinter` (so `.check` does not
run) and `host.NewtonROMFreeFidelity` ("every difference accounted for"
not printed).  Not yet looked into.  Under `-j16`, `host.ROMSourceRoundTrip`
and `tools.ReplayMetrics` can also time out; alone they pass.

### A Newton icon in the reMarkable's sidebar (planned, 2026-12-04)

Owner asked for it: a QMLDiff patch for qt-resource-rebuilder that puts a
"Newton" item in xochitl's sidebar and starts `newton-test` through
AppLoad.  Why, what exists, the firmware catch and the steps:
`docs/host-remarkable.md`, "A Newton icon in xochitl's sidebar".  Waiting
on the tablet being connected (read-only look first; ask before installing).

### The Boox's handwriting engine (2026-12-12, branch boox_myscript)

Works (`docs/recognition/boox-reader.md`).  Open:

- It leans on a private interface of the tablet's firmware (read from
  version 32198); an update may break it, and Rosetta then reads alone.
- A word with one long stroke ("ton" of "new ton") is cut in two at any
  setting of the spacing slider.
- `tools.ReplayMetrics` failed once in a full `ctest -j6` by reading one
  word *better* than it pins (first choices 5, not 4), and passes alone:
  timing under load, it seems, not looked into.

### Rosetta against the ROM (2026-12-04, branch hwr_changes)

`docs/recognition/README.md`, "Rosetta against the ROM": record a session's
engine calls, play them through both engines, compare.  The first session
now matches the ROM word for word after the `SegmentWordXGap` fix.  Next:
run every recorded session through it (the reMarkable pen logs in
`newton-re_data/move-20261204/`) and chase each difference the same way;
then the cursive engine (ParaGraph) wants the same treatment.  Without
root, `tools/newton-rom/analysis/unicorn-local.sh` provides `unicorn`; with
`-DNEWTON_UNICORN_PYTHON` ctest `tools.RosettaCalls` runs the ROM side.

### "the" read as "tke" (2026-12-04, branch hwr_changes) - explained

The first session logged with "Log handwriting" on the Move: "The quick
brown fox jumped over the lazy fox." printed three times, read "Tke quick
brown fox Jumped over tke lazy Ox", "The quick brown fox Jumped over tke
lazy fox.", "The QUICK bown fox Jumped over tke lazy fox." (20 of 27 words
exactly).  The desktop replay over the session's own store copy reads the
same.  The trace's kinds of word (`rosetta: ... kinds:`) say why "tke" kept
winning: the first "Tke" was a `wordlike` reading (any letters), was left
uncorrected, and **auto-add** put it in the personal word list in memory
(`AddWordInfo` -> `AutoAdd` -> `AddAutoAdd`; the ROM's own `AddWordInfo`
calls `AutoAdd` at 0x00079804); from then on "tke" was a `~user` word,
level with or ahead of "the" (`SharedAttrCommon`).  That was ours, not the
ROM's: `AddAutoAdd` had its test the wrong way round.  The ROM adds nothing
while Rosetta is the recogniser in use, whatever Prefs > Text Editing
Settings, "Add new words to Personal Word List" says.  Fixed 2026-12-30;
what is left is the first misreading, the writer's "h" read as "k" by the
classifier, which belongs with the item below.

### The rest of Rosetta against the ROM's code (2026-11-29)

The net and its inputs are now checked against the ROM's own code for one
sentence (`docs/recognition/README.md`, "The patternizers").  Around them -
the cutting into letters (`Segment`, `Fragment`), `CharModifyProbs`, the
search - nothing has been run against it, and joined letters are most of
what is still misread.  To do first: the emulator harness
made a documented tool in `tools/newton-rom/analysis/` (it is scratch work
now, against the project rule).  Where a
written word must be kept for a test, it is not the user's own.

### Tests that fail on main (2026-11-29, Linux, clang 18)

- `host.NewtonHostPrinter` ("card: the Names file: waited in vain") and
  `host.NewtonROMFreeFidelity` (Names: 12270 pixels not explained) fail on
  758d4e62 (the card items), which is suspected: the printer test passes on
  its parent; the fidelity test was not run there.  Nothing was traced.
- `host.NewtonPhoneCall`: the second call never becomes active, on 758d4e62
  and its parent.
- `packages.PackageManager` crashes in `TestPackagePipe` on 758d4e62 and passes on
  its parent (Release builds; see below).
- `host.ROMSourceRoundTrip` took 278 s of its 300 alone, and timed out beside others.

### Faster ctests (proposed 2026-12-11, for a branch of its own)

A full `ctest -j6` on Linux is about 30 minutes (70 of test time); the
median host test takes 7 s, but nine take over a minute (1200 s between
them).  Where it goes, and what might help:

- `romsrc.py` builds the whole object file in single-threaded Python, once
  for each of `host.ROMSourceEdit`, `ROMSourceFontEdit`, `ROMSourceLexiconEdit`,
  `ROMSourceCommitted`, `ROMSourceOriginal` (100-160 s each) and
  `ROMSourceRoundTrip` (about 380 s): profile it, or share an unedited build
  and rebuild only what an edit touches.
- `tools/host/fidelity.py` (`host.NewtonROMFreeFidelity`, about 220 s) boots
  four times in turn; the boots are independent and could run at once.
- 92 of the 198 demos walk the Setup screens first: those that do not test
  Setup could start from a store kept after one walk.
- `host.NewtonBeamNobody` (about 100 s) waits out the ROM's own IR "No
  response" time: that one is the ROM's behaviour, to be left.

### The T-Deck Max (2026-11-04)

Runs on the owner's board on the Pro's image; `docs/host-tdeck-max.md`, "State
on the board", lists what is not tried. First: a run on a Pro (the shared code
was restructured with none connected), a run on battery (light sleep, and
whether the touch chip's interrupt wakes it) and a call with a SIM.

### The T-Deck Pro's battery life (2026-11-01)

130 mA as found at first; the Newton's idle spin fixed and power management
with light sleep added, 113 mA as found with the USB away (no gain yet: the
4G module keeps the chip awake) and 63 mA with every radio off
(docs/host-tdeck-pro.md, "Battery life"; `tools/tdeck/powermeter.py
--usb-away` measures each change). The 4G module now sleeps between
exchanges (88 mA with it on and the GPS off, 80 with it off), and a text
wakes the board (RI) within 3 s; the WiFi's max-modem power save is now
the default (77 mA, 86 without); the GPS's bursts wake the chip rather than
keeping it awake (76 mA with everything on, 72 with the GPS off); the touch
panel and keyboard by interrupt (73 mA); the panel's and the mesh's tasks
waiting rather than looking every 50 and 5 ms (59 mA; `!tasks` shows each
task's time); the GPS's bursts shortened (54 mA); the Newton asleep while
the screen is locked (46 mA locked: docs/host-lock-screen.md, "Sleep").
Measure 150 s or more after a boot (the boot's profiler keeps the chip
awake until then). The reMarkable's window waits for the Newton to draw
(1% of a core idle, 20% before: docs/host-remarkable.md, "Battery life").
The Newton no longer looks every 10 ms on any host (docs/host-runtime.md,
"The idle task's wait"). Next, largest first: the Newton's sleep on the reMarkable (its e-paper keeps the
lock screen, as the T-Deck Pro's does); what the radios cost while locked
(the WiFi off, the GPS off while nobody wants a fix); the LoRa radio's lines
while it is unpowered (off draws 8-10 mA more than on); the keyboard light
on a timeout; `POF` after each panel refresh.

### A test that passes without running

`packages.PackageManager` prints "all passed" without running most of its
scenarios: `ROMAt(kSetup)` now reads the romsrc objects' copy of the
extension rather than the real package, `TestPackagePipe` throws an
unhandled pipe exception, the world warm-reboots and main carries on.
The scenarios want a package of their own (a fixture), and the test a
failure it cannot pass over.

### What the uncited ROM is (2026-10-01, "other" worked down)

`coverage.py build/MP2x00US --categories tools/newton-rom/analysis/uncited-categories.tsv`
sorts every ROM function the reconstruction does not cite by why, the
rules (a regex on the mangled name per category) being that file's; a
function's size is the distance to the next symbol, so the data behind a
module is not counted as code, and a function that is nothing but a
branch to a reconstructed one (followed through branches to branches) is
counted as an alias of it.  By functions 80.0% is cited; by bytes of
code, **88.8%**.  The rest, 335 KB in 3335 functions:

| category | functions | KB | % of the code |
|---|---:|---:|---:|
| declined: AppleTalk (LocalTalk, DDP, ATP, NBP, ZIP, RTMP, AEP, ADSP, PAP, the zones) | 971 | 107.9 | 3.6 |
| hardware: the MessagePad's own chips (Voyager, Cirrus battery and sound, 16450 UART, ADC, flash parts and the flash card alerts, card socket, resistive tablet, GPIO, interrupts, reserved flash blocks) - the host has its own behind `hal/` | 834 | 76.1 | 2.5 |
| comms not asked for: eWorld and the online services, P3, the mux, the keyboard tool, the TV remote, `TCommToolProtocol`, the high ROM's driver packages | 597 | 37.8 | 1.3 |
| memory system: MMU page tables, physical pages, the stack manager, domains - the host's memory is its own | 296 | 33.4 | 1.1 |
| declined: the ROM domain manager and XIP packages (with `RelocateFramesInPage`, a store package's page relocated where the domain maps it) | 184 | 31.5 | 1.1 |
| debugger, test harness, diagnostics (the serial/GeoPort debug links, Hammer, ARM's RDP, the test agent's desktop server and C test cases, `TMsg`, the abort handler - `docs/testing/README.md`, "What is left") | 211 | 21.7 | 0.7 |
| declined: the StyleWriter and LaserWriter LS drivers | 140 | 15.2 | 0.5 |
| performance variants (the blitter's special cases; the host's blitter is its own) | 37 | 8.2 | 0.3 |
| runtime (the compiler's C++ runtime - `__nw_v`, `__dl_v`, `__vc__`, `__pvfn__`, `__push_ddtor` - `ByteSwap`, and three one-line forms nothing on the host calls) | 11 | 0.9 | 0.0 |
| **other - what is left** | 1 | 0.0 | 0.0 |
| system patches (the host has none) | 10 | 1.1 | 0.0 |
| host stand-ins (DEVIATION: the text objects' TextWalker - the host's text layout takes the characters whole) | 10 | 1.2 | 0.0 |
| aliases of reconstructed functions (one branch to one) | 33 | 0.1 | 0.0 |

Four categories are empty since 2026-10-15 (`docs/work-log.md`): the
**protocol glue** (368 functions: the interfaces' dispatch stubs, `Sizeof`
and `ClassInfo` cited at their declarations; `TQDLibraryDriver`,
`TPinPad` and `TStoreDriver` reconstructed), the
**public API the ROM does not call** (44 functions, all reconstructed and
answered by armcpu) and the **dead in the U.S. ROM** (56: the math views,
the sixteen-bit Airus walkers, the French/German accent checks,
TextArrow, the package validation driver, the ink codec's default point
procs, `MemBufferPipe` - each reconstructed and wired in where the ROM
wires it) and the **unreferenced** (28 that nothing in the ROM refers to:
the paragraph view's older text-layout helpers, the edit view's ink
hit-testing, `ShutDownUnicode`, string helpers, empty stubs - each called
by its area's test).  No dead code is left uncited.

"Other" was 418 functions and 22.6 KB at the first count; it went down
by reconstructing what the reconstructed code calls where the ROM calls
it (SetStyle's style cache, the CS* ink layer between the natives and the
codec, `AddTabStop`, `RewindLength`, the speller's C strings, the array
helpers, V.42bis's `dict_init`, the cursor's `PtrToPtr`, ...) and by
sorting the rest into the categories above, each with its reason in
`uncited-categories.tsv` (`InitExternal`, whose work `InitQueries` does,
and the exception-cleanup procs the host's destructors stand in for are
host stand-ins).  One piece is left, inside a function that is cited but
simplified: `SaveResource`, which the ROM's `TArray::Save` reaches after
`MakeHandle`/`NameHandle` - the host's only compacts.  (`GetCStringFormat`
is reconstructed, for `IsRichCString`; the host's `TRichString::Verify`
is still a short sanity check where the ROM's, 0x001ac324, checks
character by character.)

Printing: PostScript and HP PCL to a network printer by IPP are done, and
printers on the network are found and added both ways and kept - on the
reMarkable and the T-Deck Pro too, by an mDNS question of the host's own
where it has no browse.  Left there: a PCL printer's state is not asked
(ThpPCL has no status path).

### romsrc (all text since 2026-10-15)

Where the binaries-to-text work left off (`docs/rom-free/README.md`,
"Every binary as text"):

- **The patch table's pages**: `--relayout` now moves the patch table's
  branches with ScreenBuffer and ScreenDrivers, but the page tables
  `ptpt`/`glpt` still name its old physical page (0x7ee000), and the
  NIE's imports get no 'fimp.  Nothing on the host reads either.
- **The other NTK packages in `fixtures/`** could be unpacked to source
  the same way (`romsrc.py package unpack`); only the NIE's three are.
- The ARM sources of the protocol parts are not run: the host has its own
  screen driver, and armcpu runs no protocol part (below, Comms).
- **Left of the natural form** (2026-10-31, `romsrc/README.md`, "Reading
  it"): about 40% of the functions' arguments and locals are still the
  decompiler's `a1`, `l1` (25,005 of 62,975 uses) - what neither a
  script's signature, nor the calls of its function, nor its first value
  names, and every variable of a function with more than 17 (its argument
  frame's map is sorted, so a name moves a variable); naming more is
  hand work, the build unchanged.  A number in a function's source is
  named only in a view's slot and as an error code: masks (`BAnd(x.viewFlags,
  -65)`), the time zones' offsets, the NIE's -60xxx codes (no header names
  them) and the rest are numbers; a few made-up names read oddly
  (`japanPrefectuRename`, `viewSetupFormScript_literal6`): `romsrc.py
  rename` fixes one.
- **Left of the comments** (2026-10-31, `romsrc/README.md` "Comments and
  constants"): every function is commented; the 79 places marked `looks
  like a ROM bug:` are untried - each could be confirmed on the host and,
  where real, fixed behind a switch like the C++ ones (`docs/rom-bugs.md`).
  Numbers still bare: key descriptors (written as products such as
  `2*keyFramed`, which a constant sum cannot say), `viewEffect` values
  that are no table entry, `PostCommand` codes, `textFlags`, the NIE's
  -60xxx codes, two Gestalt selectors no header names (0x200000B,
  0x200000C).  `src/views/TextView.h`'s `vjNoLineLimits = 0x01000000`
  disagrees with the Programmer's Guide (`noLineLimits` 0; 0x1000000 is
  `oneWordOnly`): check it against the text view's drawing.

### Left by decision or out of reach

- **The NIE's link modules** (Ethernet, LocalTalk, Modem & Serial PPP/SLIP)
  are ARM protocol parts with no host stand-in; by the owner's decision
  the host's own network stands in (the Host network setup,
  `comms/host/HostLink.ns`).  The Lantern card handler is re-expressed;
  its driver world (`TLanternEventWorld`) is NOT YET.
- **The math views** (classes 84-86): nothing in the U.S. ROM, its
  extension or the fixtures makes one, and the math recogniser is not in
  this ROM.
- **Recognition**: the French/German accent checks and the sixteen-bit
  Airus walkers (nothing in the U.S. ROM asks for them); the armistice
  samples (a debugger feed).
- **Hardware**: `TResistiveTablet`, `CheckTabletHWCalibration`, the
  interconnect pin's `TICHandler`, the Cirrus battery driver and the
  platform's power side, `SCCPowerInit`, `TFlashAMD`, RAM stores
  (`TStoreDriver`).
- The applications' own faults, which a MessagePad has too: Daleks tapped
  before its set-up, NetSched with no URLs, the Calls slip's delayed
  action on a closed view, Newt's Cape 2.0 refused over 1.6, RPNcalc's -0
  for negative trig results, Note2Net's hand-typed URL; Copperfield opened
  without a book.

### Comms

- AppleTalk: NBP, ADSP (with the NTK's ADSP connection and
  `TEzEndpointPipe`'s), the zones; the online services and eWorld (`EW*`);
  the TV remote; the Hammer translators; `RegisterNetworkROMProtocols`, P3,
  LocalTalk, Keyboard, VRemote and `PMuxServiceStarter` in the comm
  manager's list.
- The dock: 'rpat' and `BackupPatches` (a system patch, which the host
  cannot install), V.42bis's internal-buffer mode, tests for 'islp' and
  'gpwd'.  A real NCX backs up and restores over TCP
  (`docs/comms/README.md`, "The desktop connection"); NOT YET tried: NCX over
  localhost:3679, and with a newton on a device.
- armcpu: frames in a code binary; protocol parts through the CPU (every
  protocol part among the fixtures is the NIE's); a partly re-expressed
  package (NativeEntry's fast path goes straight into the binary); a
  RefVar handle a native keeps past its call.

### Debugging and test tools (`docs/testing/README.md`, "What is left")

Gone through on 2026-10-15; the NTK Inspector, the replay metrics and
the NewtonScript profiler are done (`docs/work-log.md`, 2026-10-15).
Prefs' Developer page switches the profiler and writes its report
(`docs/host-settings.md`, "The Developer panel"; Newton Devices'
AppleTalk panel is gone from the list).  Left: the replay metrics' word
journals are synthetic (above, "How well the recognisers read synthetic
writing").

Not worth doing on the host (reasons in that page): the Hammer and
GeoPort debug links and ARM's RDP (no Hammer, no armsd, no debug card;
the task stack limits serve only them), the AppleTalk test server, C test
cases and tests on a store (no Apple test suites, no `'tstp` parts),
`TMsg` and the abort handlers.

### Frames and the rest

- `instance:Dispatch` on a protocol that is not a monitor: a host
  protocol's methods are C++ virtuals and need numbered thunks to be
  called by dispatch slot (a monitor's already work).  Nothing in the ROM
  or `fixtures/` calls `Dispatch`.
- The views' NOT YET markers left (`analysis/notyet.py src --area views
  --all`) are none a user reaches on the host: the math views, `AddTabStop`
  and the serial-port `TKeyboardTool`.
- Packages: XIP packages (the ROM domain manager's page faulting, about
  11 KB); a card's `'stor` event and `GetCardReinsertionInfo`; an ATA
  card's store - Apple's ATA Support package (fixtures/packages/drivers/)
  through armcpu, the ROM's side being done (`docs/stores/README.md`,
  "ATA cards"): a card partitioned, formatted, mounted, written, read
  back after a restart, unmounted, taken out and put back, through the
  package's own slip, and pulled out while mounted (the package restarts
  the machine, which the host now does: `docs/host-runtime.md`, "A
  restart") - `docs/armcpu/README.md`, "Stores, store events and the private jump
  table"; an
  ATA card's ARM610 boot code, which the ROM jumps into.
- The system alerts: the card position alert's trigger, the fault
  monitor's route into `ReinsertCard`, the screen semaphores.
- Flash stores past 128 MB (the migrated-entry cap: slow lookups, or
  256 KB erase regions - the owner's call).  A round trip with a real
  Einstein build (an image it wrote, one of ours opened in it).
- How well the recognisers read synthetic writing: the ROM's accuracy
  harness now measures it (`tools/recognition/replaymetrics.py compare`:
  on "ton to on no it" ParaGraph has all five right first, Rosetta four);
  a perfectly round "c" ties every reading in Rosetta.  Left: recording
  real ink with its labels (the tool's writer makes synthetic lower-case
  a-z only), and the shapes and field control strings untested.  An
  emulator trace (`BPNetEvaluate`, the xr streams) would be the reference
  if one is ever wanted.
- Sound heard by ear (windowed `newton --script src/host/demo/sound.ns`,
  then the Recorder); GSM against the standard 06.10 test sequences.
- A package with a `'book` part in `fixtures/` (Copperfield has only read
  the help book).
- Comms demos that still sleep fixed times (echo, dns, stream, inet,
  inetfsm).

### The ROM-free track, optional later

A strike's derived
metrics recomputed from its glyphs.  An oracle for the builder:
**mosrun** (https://github.com/MatthiasWM/mosrun) runs Apple's MPW-based
Newton tools (ARM6asm, ARMLink, Rex) on the host, so a ROM extension made
by Apple's Rex builder could be compared with ours byte for byte; Kelvin
Sherlock's **mpw** (https://github.com/ksherlock/mpw) is a second opinion.
Either must be vendored or fetched by a documented script if used.

## Working notes that keep being needed

- **Worktrees**: never put a junction or symlink to a shared build
  directory (e.g. `build/MP2x00US`) inside a git worktree - `git worktree
  remove --force` deletes through it; copy what the tests need instead.
- **Committing beside other agents**: commit with `git commit -m ... --
  <paths>`, which takes only those paths, so nothing another agent has
  staged is swept in.
- **Heap damage**: `NEWTON_HEAPCHECK=N` (every Nth allocation; 1 for
  all) makes `newton` walk the newt task's heap after allocations and
  before every `DisposPtr`, and stop at the first damaged block with the
  C stack as image offsets for `tools/host/whichfunction.py`
  (`host/HostHeapCheck.h`; `NEWTON_HEAPDUMP` lists the blocks as it
  goes).  A ROM size handed to an allocator for a struct with pointers
  in it is the usual culprit: grep for literal sizes.
- **Host tests wait on conditions**: a demo loads `common.ns`
  (`HostInclude`), polls with `waitFor` and ends with `HostQuit()`;
  never a fixed wait for something asynchronous.  `tools/host/stress.py`
  reproduces a timing race.  A test comparing two readings of the clock
  pins it (`SetRealClockSeconds`).  Run `analysis/romsizes.py` (and
  `--lp64`) after reconstructing message or reply code.
- `ldr rX,[sp,#odd]` with no `asr #16` after it loads the whole rotated
  word: the compiler is doing packed 32-bit arithmetic on two halfwords
  and keeping the low half, not reading the wrong field (a "ROM bug" was
  once reported from this misreading).
- Unaligned `ldr rN,[X+2]` rotates the aligned word right by 16 - read
  halfword loads out of the disassembly, never the decompiler. Halfword
  stores come out as two `strb`. This matters most in functions that
  build `Rect`s and `Point`s on the stack.
- The view classes have no vtable in `romfacts.json` - they are built
  by `BuildView`, not by a self-allocating constructor - so a virtual
  call like `add pc,r3,#0x148` cannot be named from it.
  `analysis/vtable.py build/MP2x00US --find <mangled name> --slot 0x148`
  works back from any method of the class to the table it sits in.
- A function with more than four arguments spills the rest above the
  frame: with `sub r11,r12,#N`, argument five is at `[r11,#N]`. The
  decompiler often loses these entirely.
- `__rt_sdiv`/`__rt_udiv` take (divisor, dividend) and answer the
  quotient in r0 and the remainder in r1.
- `TArray::IArray(elementSize, count)` sets `fCount = count`: the array
  *has* that many entries, so `TStroke::Make(n)` starts with n points at
  nought. Use `Make(0)` when the points are to be added, `Make(n)` when
  they are to be written in place.
- ROM arithmetic wraps; host `long` is 32-bit on Windows and traps under
  the sanitiser. Wrap explicitly through `uint32_t` (not `ULong`, which is
  pointer-sized on the host - see below).
- **Editing the sources from a script: match the file's line endings.**
  Most of `src/` is CRLF in the working copy and LF in the repository.
  A Python helper must read and write with `newline=''` and splice with
  the endings the file already has, or the whole file shows up as
  changed. `sed -i` is safe; a bare `io.open(p, 'w')` is not.
- A Bash heredoc whose delimiter is *not* quoted (`<<PY`, not
  `<<'PY'`) runs command substitution on the backticks inside it,
  which silently mangles any Python that writes Markdown.  Quote the
  delimiter and put paths in the script rather than interpolating
  them.
- A `\n` inside a C string literal written through a Bash heredoc loses
  a backslash (the helper then writes a real line break into the C
  string, and the file no longer compiles).  Write any helper that edits
  sources with the Write tool and run it with `python file.py`; never
  pipe Python through a heredoc.
- `git checkout -- <file>` throws away uncommitted work. Commit the
  piece first, or stash it.
- `RemoveView(parent, child)` takes two arguments; calling it with one
  throws `evt.ex.fr.intrp` from inside `Eval`, which is easy to misread
  as a fault in whatever was being tested.
- A `StyleRecord`'s scalars now start clear (`qd/Fonts.h`), because the
  ROM's callers allocate theirs in cleared memory and rely on it. It
  holds a `RefStruct`, so it still must not be `memset`.
- A test that starts the recognition system without booting must put a
  `userConfiguration` and an `international` frame in the globals first:
  `ReadCursiveOptions` reads both, as it does on a real machine.
- A test that needs the protocol registry (anything making an instance
  by name) must run as the kernel services task: `gHostKernelServicesTask
  = ...; OsBoot();`, ending with `HostStopTasks()`.
- A `starterParagraph` form is built through the `'para` stationery,
  which only a booted Notepad has registered; a test that has no
  stationery can check the form but not the view made from it.
- `coverage.py --check` matches one citation per line and checks the
  mangled name against the ROM's symbol at that address - a plain name
  where the ROM has a mangled one (or the other way round) is reported.
- **`ULong`, `Long` and `SLong` are pointer-sized on the host**
  (`uintptr_t`, `src/ddk/NewtonTypes.h`), while plain `long` is 32 bits
  on Windows.  So an `Int64`'s `lo`, a `TTimeout`, a `TRegister` read
  back as a `ULong`, all hold more than 32 bits: truncate explicitly
  where the ROM's word is 32 bits (`(ULong) (uint32_t) x`).  This is
  what made the clock jump at 2^32 ticks.
- A running `newton.exe` cannot be relinked: stop it before building.
- **Several agents in parallel**: each builds in its own directory
  (`build/host` for one, `tmp/build-<area>` for the others), stages its
  own files path by path (never `git add -A`/`commit -a`), and keeps the
  shared tree compiling between steps - one agent's broken file stops
  everyone's `newton` linking.  Only ever stop a process you launched
  yourself, by the PID kept at launch.  Heap damage from one area shows
  up as hangs everywhere: run booted demos under `NEWTON_HEAPCHECK`
  before committing.
- A host that looks hung: `tools/host/stacksample.py <pid>` (its busy
  thread's stack, no debugger needed) and `NEWTON_TRACE_UPDATE=1` (each
  region repainted) - `tools/host/README.md`.
- `test_Views` leaves the port's visible region narrowed by earlier
  tests (160x100 at one point); a test that checks update regions should
  not assume the whole screen is visible.
- A script run by `newton --script` sees a fresh store unless `--store`
  is given, so it walks the Setup assistant first (`walkSetup` in
  `common.ns`).  Pen demos: a tap within half a second of the pen coming
  up after writing is more writing, and a press within 60 ticks of the
  previous click is a tap-drag's second half - wait on `Ticks()`.
- **A reference for the cursive reader**: PhatWare, who bought
  ParaGraph's recogniser, published a descendant of it under the GPL v3
  (https://github.com/phatware/WritePad-Handwriting-Recognition-Engine;
  `WindowsTools/NNLegacyTool/` is the oldest tree - LOW/, XRWS/, POST/).
  It is a later version and not the ROM, so it is never transcribed: it
  names things (the xr types are its `X_...` codes, `LOW/STD/XR_NAMES.H`)
  and says what a function is for, and where the ROM and the port
  disagree with it, the ROM's disassembly decides.  A transcribed store
  order is the thing to check first when a stage's output looks mirrored
  or shifted.
