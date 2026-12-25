# An Android host (the Viwoods AiPaper Mini)

Status (2026-10-25): **runs on the Viwoods AiPaper Mini and the Supernote Manta**
(the owner's report: fast on both, the Manta a little faster).  Not yet done:
keyboard, pressure and the eraser ("Not yet verified").

The target is the Viwoods AiPaper Mini: an 8.2" black-and-white e-ink tablet,
1920x1440, Android 13, an octa-core 2 GHz SoC, 4 GB, an EMR stylus (specs from
the reviews at parkablogs.com and the Galaxus listing; the stylus model's name
differs between them).

## Build

NDK r27 or later (Homebrew's `android-ndk` cask; r20 is too old for this
code), the Android SDK's build-tools and a JDK:

    cmake -G Ninja -S src -B build/android -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_TOOLCHAIN_FILE=$PWD/src/cmake/android-ndk.cmake \
        -DNEWTON_HOST_NEWTONSCRIPT=$PWD/build/host/host/newtonscript
    cmake --build build/android --target newton_android romsrc
    python3 tools/android/build_apk.py
    adb install -r build/android/newton.apk
    adb logcat -s newton

- `src/cmake/android-ndk.cmake` wraps the NDK's toolchain file (arm64-v8a,
  android-26, a static libc++, `char` kept signed as on the other hosts).
- `NEWTON_HOST_NEWTONSCRIPT` is a `newtonscript` that runs on the build
  machine: the object file (`romsrc-objects.bin`) is compiled by it, as in the
  reMarkable cross build.
- `newton` (the executable) builds too and runs headless under `adb shell`;
  `newton_android` is the same program as `libnewton.so`, a NativeActivity's
  library.
- `tools/android/build_apk.py` packs `libnewton.so`, the object file and the
  word chooser's counts (`english-words.bin`; both as assets) and
  `tools/android/AndroidManifest.xml` into a signed APK with the SDK's own
  tools (aapt2, zipalign, apksigner), no Gradle.  It makes
  `~/.android/debug.keystore` when there is none.

## How it runs

- `host/android/AndroidMain.cpp`: `android_main` copies the object file and
  the word chooser's counts out of the assets into the app's private directory
  (when the bytes differ from the copy there: the size says nothing, the object
  file being padded to the same length build after build), sends stdout and stderr to
  logcat, runs newton's `main` on a thread of its own (16 MB stack) with
  `--objects ... --store <dir>/Internal.store`, and pumps the activity's events.
- `host/android/HostWindow.cpp`: the host window (`host/HostWindow.h`) on the
  activity's `ANativeWindow`.  A render thread looks thirty times a second and
  draws only when the display changed (an e-ink panel should not be redrawn
  for nothing), comparing a copy of each row, as the Newton may be drawing in
  it meanwhile; each display pixel is a whole number of screen pixels,
  centred, the rest white (the 320x480 display is shown 4x on 1440x1920).  The
  stylus, a finger or a mouse is the pen, in eighths of a display pixel, with
  the stroke's history between events; the eraser end is ignored.

## Fast ink

- **Supernote Manta**: `host/android/EinkDirect.cpp` sends changed regions
  straight to the e-ink driver `/dev/ebc` (the interface of MPdairy's
  fasteink library); only when the driver reports the Manta's exact layout.
  Confirmed by the owner: writing is fast.  `NEWTON_EINK_DIRECT=0` turns it off.
- **Viwoods AiPaper Mini**: the hidden `android.os.enote.ENoteSetting` is
  called through java reflection *from native code* (`HostWindow.cpp`,
  InkOpen/InkMode), so the APK has no Java and Play Protect does not warn (a
  `classes.dex` made it block the install).  The window is drawn as usual; the
  panel's picture mode is FAST (4) while the pen is down, GL16 (3) to read, and
  one GC (17) full refresh 1.2 s after the pen rests, to clear the ghosts.
  `initWriting()` also switches on the system's own instant pen stroke
  (jdkruzr/ViwoodsAppDev documents it); it is set to a pen of narrow width
  (`setAutoDrawToolType(2)`, `setAutoDrawPenWidthRange(2,5)`, a guess in the
  API's units; `NEWTON_PEN_WIDTH=min,max`) so that it matches the Newton's ink -
  with its default thick stroke writing felt slow.  (Tested by the owner: "a bit better" than the 4 ms look-interval build without it.)  The app cannot reach the
  panel driver itself (a MediaTek board; /dev is closed to apps - `build_apk.py
  --diag` makes an APK that shows what an app can open).  Tried and dropped: the
  writing overlay Bitmap (`renderWriting`) - slow, ghosts; a Java class
  (`classes.dex`) - Play Protect blocks the install.
  Confirmed by the owner: much faster (as a dex build).  The writing overlay
  of the same API (a Bitmap drawn into and `renderWriting`) was tried first:
  unusable, bad ghosting.  `NEWTON_FAST_INK=0` turns it off.

## Sound

`host/android/HostAudio.cpp` plays the Newton's sound through AAudio (added
2026-12-11, after the owner found the Boox Note Mini C silent: until then the
Android build used the null backend, so the volume slider moved and nothing
played).  A shared output stream, 16-bit mono at the Newton's 21600 Hz
(Android's mixer resamples), driven by its data callback: `HostAudioPlay` (the
sound server's task, which must not wait) copies each buffer into a ring of a
fifth of a second, dropping what does not fit as the ALSA backend does, and the
callback takes from the ring, or plays silence.  The stream stops itself after
two seconds of silence and the next buffer starts it again.

The first version wrote into the stream instead.  It ran dry between every two
sounds, and Android's track, disabled by the underrun ("restartIfDisabled ...
disabled due to previous underrun" in logcat), waited for a start threshold
before it played again: a tap's click sat in the stream and came out late with
the next sound, whose middle then overflowed the stream - a "double sound"
opening the Extras drawer.  The trace showed it, and shows the callback version
clean (no drops, no underruns; tried by the owner: "sounded great").  The trace:
`adb shell setprop debug.newton.sound 1` before newton starts logs each buffer
(`[sound] +ms: samples, taken, peak, #fingerprint, ring, underruns`); `0` turns
it off.

The tablet's volume buttons are left to the system (the window takes motion
events only) and set the media volume; the Newton's slider is a gain on the
samples (`hal/host/HostSoundDriver.cpp`).  Headphones plugged in or out
disconnect the stream; it is opened again on the next buffer.  logcat shows
`[host] sound: ... Hz asked, ... Hz on the device` when it opens, or
`[host] no sound: <reason>`.  Confirmed by the owner on the Boox Note Mini C
(2026-12-11): sound plays.  It was very quiet at first with the Newton's slider
at the top: the slider only scales down from full, and the tablet's media
volume was at 5 of 15.  The Note Mini C has no volume buttons; its media volume
is set in the Boox control centre (`adb shell dumpsys audio`, "STREAM_MUSIC",
shows it).

### The microphone

A note with a recording in it is NewtonOS's own: the Notepad's New, then
Recording (`|SoundPaper:NSG|`), and the Sound Recorder in Extras.  Both record
through `HostMicrophoneRecord`, an AAudio input stream filling a ring of three
seconds.  A thread (`nt-mic`), started by the first buffer the Newton asks for,
opens the stream, and closes it two seconds after the last one, so the tablet's
microphone is on only while the Newton records.  Samples are handed over once a
tenth of a second more than was asked for has arrived; until then, and for what
is late, the recording is silent.

Android asks the user for the microphone (RECORD_AUDIO, a run-time permission)
the first time the Newton records; what is recorded before the answer is
silence, so the first recording is best made again.  The question is asked from
C++ (`HostAndroidAskToRecord`, HostWindow.cpp) and its answer polled for, since
only Java code of the app's own is told it.  Refused, recordings stay silent;
the tablet's settings (Apps, Newton, Permissions) change it.

Android hands over the microphone's plain samples, which are quiet: the first
recordings on the Boox Note Mini C were complete but barely heard, and brought
up they hissed.  So the steady noise is turned down first (`host/NoiseCleaner.h`,
spectral suppression, by up to 15 dB) and speech then levelled
(`host/AutoLevel.h`: brought to about -12 dB, up to 26 dB of gain, pauses left
alone, peaks bent rather than cut off); the Newton's "Recording volume" comes
after both.  The hiss is the microphone's: what is above the recording's 4000 Hz
does not fold back into it, the ROM's resampler filters it out (measured: a tone
of 4500 Hz and up comes out 45 dB down or more).

logcat shows `[host] microphone: listening, ...` and, when it closes, how many
samples were heard, dropped (the ring full) and late, the loudest, the level
before and after, and the noise; with `debug.newton.sound` 1, each buffer.  Tried by the owner
on the Boox Note Mini C (2026-12-11): the question, then recordings of ten and
of 74 seconds played back whole, nothing dropped or late; with the cleaner and
the level, less hiss and a natural voice (a level of 1466 brought to 3288, the
noise measured at 100).  Android gives noughts while the microphone starts; the
cleaner first took them for the room's noise and cleaned nothing
(`NoiseCleaner::kNoSound`).

**How loud it plays** is two settings, one on the other: the tablet's media
volume and the Newton's slider, which starts at half the amplitude and only
turns down.  The owner's choice on the Boox: the media volume at its loudest
(15 of 15, in the control centre), and the Newton's slider for the rest.

## The battery

Linux's `/sys/class/power_supply`, where the other Linux hosts read it, is
closed to an Android application ("Permission denied"), so the Newton took the
tablet for a machine with no battery of its own: always full, never plugged
in.  `HostAndroidBattery` (`host/android/HostWindow.cpp`) asks the system
instead - the sticky broadcast `ACTION_BATTERY_CHANGED`, through JNI, no
permission needed - for the level, whether it is plugged in and charging, the
voltage and the temperature (not the current: its sign and unit differ between
makers).  `AndroidMain.cpp` gives it to `power/host/HostBattery.h` as the
source.  logcat has a line `[host] battery: 100%, plugged in, full` at the
first reading and at each change.  A thread, `nt-battery`, looks once a second
and tells the Newton of a change (`HostBatteryChanged`: the ROM's own `'pwch`
event, which the MessagePad's battery driver sent, and which the battery gauge
listens for).  The gauge by itself looks every ten seconds, which is too late
on the Boox: off the mains it suspends the whole tablet three seconds after
the last touch, so the gauge said "Adapter" for as long as it was left alone.
After the cable is pulled the tablet stays awake about five seconds.
Measured on the Boox (2026-12-11, `/proc/<pid>/task/*/schedstat` over 64.5 s,
plugged in, Newton open and left alone): `nt-battery` ran 36 ms, 0.06 % of one
of the eight cores (`nt-tilt` 22 ms); the system's side of each asking is not
in that figure.  Suspended, the thread does not run.  The owner saw "Battery"
come up when the cable was pulled.  Plugged in, the Newton now
knows it, and as on a MessagePad its idle timer then follows the Sleep
preference's setting for that.

## The clock through a suspend

The Boox suspends three seconds after the last touch, and Android's
`CLOCK_MONOTONIC`, which the host's clock is, stands still meanwhile: the
Newton's time fell behind by every suspend (5:28 for 5:36 after 27 minutes,
2026-12-12).  The real-time clock now adds the time spent suspended
(`HostSuspendedNanoseconds`, `hal/host/HostIdleWait.h`: `CLOCK_BOOTTIME` less
`CLOCK_MONOTONIC`, on every Linux host).  The timers do not, so a suspend is
not idle time to the Newton's sleep timer.  `nt-battery` notices a suspend
within a second of its end and wakes the idle task, so an alarm that came due
meanwhile goes off then.  The clock on the screen is drawn again by its own
idle script, up to 30 seconds after.  NOT YET: an alarm does not wake a
suspended tablet (that wants Android's AlarmManager).

## TLS

Mail and `ipps://` printers want TLS, and Android has no OpenSSL an application
may link.  `tools/android/openssl-android.sh` builds a static one with the NDK
(OpenSSL's own release, its SHA-256 checked) and prints the options to add to
the `cmake` line above:

    ANDROID_NDK_HOME=<ndk> tools/android/openssl-android.sh

Without them the build has no TLS, and a mail server that wants it cannot be
used.  The certificate authorities trusted are the tablet's own
(`TrustAndroidAuthorities`, `print/host/tls/HostTLS.cpp`).  To try them, the
target `test_HostTLS` pushed to `/data/local/tmp` and run there:
`test_HostTLS trust imap.gmail.com 993`.

## A crash

`adb logcat -d -s newton` has the crash report of every host: the signal, the C
stack and the words on the stack that point into the program, as image offsets
(`host/HostCStack.h`: `dladdr` and the C++ runtime's unwinder here).  Look an
offset up in the unstripped `build/android/host/libnewton.so` of the same build
with the NDK's `llvm-symbolizer --obj=<libnewton.so> <offset>`.

## Installing packages

The Newton's serial port is a TCP port of the tablet's own, 127.0.0.1:3679, as
on the other hosts, so a computer on the USB cable can dock with it:

    adb forward tcp:3679 tcp:3679
    python3 tools/dock/dock.py --package <file.pkg> [--package ...] --connect 127.0.0.1:3679
    adb forward --remove tcp:3679

The manifest asks for INTERNET for this and for the Newton's TCP/IP: without it
Android refuses an application every socket ("no serial port on 3679").

## Recording a session of writing

While Prefs > Developer > **Log handwriting** is on, the pen is kept in files
(`host/HostPenRecord.h`), with what newton prints beside it - logcat holds
only the last few minutes of that:

    adb shell ls /sdcard/Android/data/com.matthiasm.newtonre/files
    adb exec-out cat /sdcard/Android/data/com.matthiasm.newtonre/files/<file> > <file>

`pen-<date>-<time>-<width>x<height>.log` is the reMarkable's pen log format,
for `src/host/demo/penreplay.ns` at `--display <width>x<height>`;
`words-<date>-<time>.log` is what each word was read as, on the same clock.

Neither file has anything written while the mail account's form is open
(`docs/host-settings.md`, "Passwords"): a session played back has a gap there.

The pen file keeps more than the Newton is given (2026-12-16, for training
handwriting recognisers):

- each point's **own time**, the motion event's (Android's event clock is
  `CLOCK_MONOTONIC`, the steady clock the traces are stamped with), so the
  points Android batches into one event keep their times - before, a batch's
  points all had the time it was handled at, a dozen to a millisecond;
- after x and y on a down or a move, the pen's **pressure** (0 to 1, as
  Android reports it), its **tilt** from upright and its **orientation**
  (radians): `ms what x y pressure tilt orientation`;
- the stylus **near the glass** without touching it, `what` 3 (a hover),
  with the same numbers (the Boox's pen is in range only about 0.1 s either
  side of a touch).

`HostPenReplay` reads the first four numbers of a line and passes hovers
over, so old and new files play back the same.  (A finger's first points,
held back until it has stayed down, keep four numbers.)  The Newton itself is still given a fixed pressure (the ROM's
recognisers drop it anyway: `recognition/Stroke.cpp`).
The directory is the application's own: other applications cannot read it, a
computer allowed USB debugging can.  **Everything written while the switch is on
is in it**, and the files stay until they are deleted.  The switch is off again
when newton starts.  (`adb pull` fails on the Boox; `exec-out cat` works.)

## Screen size

Prefs has a **Screen** panel (beside Host; `host/HostSettings.ns` puts the
screen's settings on a page of their own) with "Screen (next start)": the
MessagePad's 320x480 (the default), or the activity's window over a scale from
1x to 4x in half steps - on the Boox Note Mini C's 1536x2048, 1536x2048,
1024x1364, 768x1024, 614x818, 512x682, 438x584, 384x512.  The choice is kept
beside the store (`Internal.store.host`, `screenHalves=` in halves; the
reMarkable's whole scales are `screenScale=`) and takes effect when newton next
starts (Shut down, or close it from Recents).  At a half scale the display's
pixels are alternately one screen pixel wider and narrower, nearest-neighbour;
the pen is mapped the same way.  Tried by the owner on the Note Mini C at 3.5x
(2026-12-11): works.  Fixed sizes drawn sharp with margins are an idea for later.

## CPU

The render thread waits for the Newton to draw (`HostWindowScreenChanged`), for
the pen to go down or up, a new window or the stop; it looks every 4 ms only
while the pen writes or a refresh is pending.  Until 2026-12-11 it compared the
whole display with its copy every 4 ms: on the Note Mini C at 438x584 that was
about 10% of a core, the app about 20% of a core with nothing happening; since,
0.2% idle, and writing works as before (the owner, with handwriting logging on).

Threads are named, so `adb shell ps -T -p $(adb shell pidof com.matthiasm.newtonre) -o TID,TIME+,CMD`
(taken twice, some seconds apart) says which part is busy: `nt-render`,
`nt-machine` (newton's main), `nt-log`, `nt-watchdog`, and each Newton task as
`nt-` and its four characters (`nt-inkr`, `nt-newt`, ...: `os600/kernel/host/TaskRuntime.cpp`).

## Palm rejection

`HostAndroidInput` (HostWindow.cpp): a stylus is the pen; a finger is too unless
a stylus is touching or hovering, or was within 0.7 s (the resting hand), or the
touch is a palm (contact wider than 220 px, about 19 mm, or a second pointer);
a rejected touch stays rejected until lifted, and a finger writing when the
stylus comes is lifted from the page.  Checked by the owner on both tablets
("seems to be OK"); the size limit is a guess.

**The Boox Note Mini C** (2026-12-11) let a resting hand move the caret: its
touch panel reports no contact size (`getevent -lp`: no `ABS_MT_TOUCH_MAJOR`;
`dumpsys input`: "TouchMajor: unknown range", Android's palm rejection off), so
the size test never fires, and its pen is in range only about 0.1 s before it
touches and after it lifts, so the 0.7 s rule does not cover a hand put down a
second later.  A raw recording (`adb shell getevent -lt`, all devices: it takes
one device or none) showed each palm as a single contact of 18 to 50 ms.  So a
finger now counts only once it has stayed down 80 ms (`kFingerSettle`; its
points meanwhile are held and then delivered, and a shorter touch is dropped),
and the Screen panel has **"A finger is the pen"** (the reMarkable's setting,
`HostWindowOption("touch")`) to leave the writing to the stylus alone.  Tried
by the owner: a tap then the hand put down no longer moves the caret.

**The eraser** writes as the pen does (the Screen panel's **"The pen's eraser
writes too"**, `HostWindowOption("eraser")`, on until turned off).  The Boox's
pen has a button that makes it an eraser, easily pressed without noticing: in
the owner's note of 2026-12-12 eight strokes came as tool type 4 and, the eraser
being ignored then, were neither drawn nor read.  logcat shows which it is, with
nothing of newton's: `TouchInteractionService: Intercept gesture isPenDraw type`
2 (pen) or 4 (eraser).

## Turning

The app stays portrait (the manifest).  The Newton's own **Rotate** (Extras)
makes its display landscape; the window reads the display's shape each round
(`HostWindowDisplayShape`) and draws it sideways on the portrait screen, a
quarter clockwise for the Newton's orientation 1 and anticlockwise for 3, as a
MessagePad's is drawn - the tablet is turned to read it - and turns the pen's
points back (`gQuarters`, `DisplayAt`, `TurnRect`, `PenAt`).  The drawing works
in the picture's pixels, so the e-ink paths (the Manta's direct updates, the
Viwoods overlay) need nothing of their own.

**"Turn with the tablet"** (Screen panel, off by default,
`HostWindowOption("followTilt")`): a thread `nt-tilt` reads the accelerometer
five times a second while it is on and the activity is in front; the tablet
held on its side for half a second asks the Newton to turn
(`HostWindowDeviceRotation`, as AppLoad's rotation does on a reMarkable,
`host/HostOrientation.h`), held upright again to turn back; flat or upside
down asks nothing.  The system's own auto-rotate should be off: with it on, the
Boox turns its screen and shows the portrait app on it with a blank strip
(`adb shell settings put system accelerometer_rotation 0`, or the control
centre).  Tried by the owner on the Note Mini C (2026-12-11): both sides and
back upright.

## Not yet verified / left to do

- Running on the tablet at all.  The tablet's adbd refuses `shell`, `push`,
  `logcat` and `install` ("not support command ..."), so the APK has to be
  copied over (file transfer or a browser download) and installed from the
  tablet's file manager, with no logcat.
- **E-ink refresh**: the window is drawn as an ordinary Android surface.
  Whether the tablet's UI does partial refresh for it, how much it ghosts and
  whether Viwoods has a refresh API or mode for apps are unknown.
- Keyboard (none), pressure, erasing with the eraser, palm rejection,
  an app icon, packages by the file
  picker, and suspending the machine when the app is in the background.
- targetSdk is 30: reports on Viwoods' fast-ink mode say the app must run in
  the `untrusted_app_30` SELinux context to use it.  Fast ink is
  `android.os.enote.ENoteSetting`, a hidden API called by reflection
  (`setPictureMode`: 4 fast, 3 GL16, 17 full refresh), so it needs a small
  Java (dex) part; the APK is pure native (`hasCode="false"`) for now.
