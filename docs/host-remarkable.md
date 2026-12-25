# A reMarkable Paper Pro host

The owner has a reMarkable Paper Pro and running Newton OS on it has been a
goal of the project from early on.  This page is the study and the record of
the port: what the tablet is, how a third-party program gets its screen and
its pen, why the port goes through AppLoad's *qtfb* first and rmkit second,
the build, what was done (on the branch `rmpp`), what the real tablet has
already shown, and what is left.

Status (2026-10-02): **newton runs on the Paper Pro's glass, with the
Marker** - launched from AppLoad, through Setup and writing in the Notepad
(what the spike showed, item 6).  Before that:  Cross-compiled on
the Windows development machine, copied over SSH and run headless, it boots
to the Setup assistant in about three seconds and its screen is
*byte-for-byte* the Windows build's.  The display backend
(`src/host/remarkable/`) shows the Newton's screen through AppLoad's qtfb and
takes the pen back; it has been run end to end against a stand-in for
AppLoad under qemu (Welcome shown at 4x, the Continue button tapped through
the qtfb pen events, the calibration screen shown), and the rmkit variant the
same way through AppLoad's own qtfb-shim.  The on-glass test needs xovi
activated on the tablet, which restarts its UI - "On the device" below.

## The tablet (as measured on the owner's, 2026-10-02)

`tools/remarkable/rmprobe.c` (built by `build_probe.py`, copied to
`/home/root/newton/` and run over SSH) printed this; the published specs
agree where they overlap.

| | |
|---|---|
| SoC | NXP i.MX 8M Mini, four Cortex-A53 at up to 1.8 GHz (`compatible: fsl,imx8mm`, model `reMarkable Ferrari` - *ferrari* is the Paper Pro's code name, *chiappa* the Paper Pro Move's) |
| RAM / storage | 2 GB (1.6 GB available with the UI running); 33 GB free on `/home`, `/tmp` and `/dev/shm` 981 MB tmpfs |
| OS | Codex Linux 5.5.125 (Yocto *scarthgap*), reMarkable software 3.25.1.1, kernel 6.12.34, **glibc 2.39**, BusyBox userland (no `timeout`; `head -n N`) |
| `char` | unsigned (aarch64 Linux's ABI) |
| display | 11.8" Canvas Color (E Ink Gallery 3), 1620 x 2160 at 229 dpi.  **No `/dev/fb0`**: the panel is `/dev/dri/card0`, held by `xochitl` (the reMarkable UI), which drives it through its own Qt platform plugin (`libepaper.so`) and scene-graph plugin (`libqsgepaper.so`) - the waveforms are worked out in user space |
| pen | `/dev/input/event2` "Elan marker input": ABS_X 0..11180, ABS_Y 0..15340, pressure 0..4096, tilt, hover distance, eraser, side button |
| touch | `/dev/input/event3` "Elan touch input": multitouch, 2064 x 2832 |
| buttons | `/dev/input/event0` the power key; `/dev/input/event1` "Hall effect sensors" (the folio's cover) |
| sound | none (no ALSA library, no loudspeaker) |
| libraries | libstdc++ present; no X11, no ALSA |
| network | Wi-Fi (2.4/5 GHz); USB ethernet at 10.11.99.1 for SSH |

Sources: [reMarkable Paper Pro features](https://remarkable.com/products/remarkable-paper/pro/details/features),
[Good e-Reader's specs](https://goodereader.com/blog/electronic-readers/everything-you-need-to-know-about-the-remarkable-paper-pro-with-color-e-paper),
[developer mode](https://developer.remarkable.com/documentation/developer-mode),
[the SDK](https://developer.remarkable.com/documentation/sdk) (Yocto toolchains named
`meta-toolchain-remarkable-<os>-ferrari-public-x86_64-toolchain.sh`, target
`aarch64-remarkable-linux`, `cortexa53`).

### Running third-party programs

Developer mode (Settings > General > Paper tablet > Software > Advanced >
Developer mode) wipes the tablet once, keeps the disk encrypted, shows a
warning at every boot and gives root over SSH (`ssh root@10.11.99.1` over
the USB cable; the password is under General > Help > About > Copyrights
and licenses; `rm-ssh-over-wlan on` for Wi-Fi).  The owner's tablet is in
developer mode with key authentication.

Because xochitl owns the panel through DRM and a user-space waveform engine,
a program cannot simply map a framebuffer as on the reMarkable 1 and 2.
The community's answer is **xovi** (an `LD_PRELOAD` extension loader for
xochitl) with the **AppLoad** extension
([asivery/rm-appload](https://github.com/asivery/rm-appload), GPL-3): a
launcher inside xochitl that runs "external" applications and lends them a
**qtfb** framebuffer - xochitl draws it with its own waveforms.  Its
`shims/qtfb-shim.so` (an `LD_PRELOAD` library) makes a program written for
the reMarkable 2's `/dev/fb0` and `/dev/input/event*` a qtfb client; that is
how KOReader runs on the owner's tablet.  xovi, AppLoad, the shim and
KOReader are installed there already (`/home/root/xovi`,
`/home/root/shims`, `/home/root/xovi/exthome/appload/koreader`), with
**xovi-tripletap** (a triple press of the power button starts xovi, which
restarts xochitl with the extensions loaded).  xovi does not survive a
reboot.  Toltec, the package manager of the reMarkable 1/2 era, is archived
and does not support the Paper Pro; **Vellum** (apk-based,
[vellum-dev/vellum](https://github.com/vellum-dev/vellum)) is its
successor and is present on the tablet (`/home/root/.vellum`).

### The qtfb protocol

What newton speaks, from AppLoad's `src/qtfb/common.h` (and the C++, Rust
and Zig clients, [zqtfb](https://github.com/0xdeb7ef/zqtfb) among them; all
GPL-3, so newton's client is written afresh from the protocol -
`src/host/remarkable/QTFB.h`, its layouts pinned by `static_assert`s):

- AppLoad starts the application with `QTFB_KEY` in its environment;
- the program connects a `SOCK_SEQPACKET` Unix socket to `/tmp/qtfb.sock`
  and sends a 24-byte message: *initialise* with the key and a pixel format
  (RGB565, RGB888 or RGBA8888 at the Paper Pro's, the Move's or the
  reMarkable 2's size) or *custom initialise* with a size of its own;
- AppLoad answers with a shared-memory key: `shm_open("/qtfb_<n>")`, mapped,
  is the framebuffer;
- *update* (whole, or a rectangle) puts it on the glass; *set refresh mode*
  picks the waveform for the following updates (ufast, fast, animate,
  content, UI); *request full refresh* flashes the panel clean;
- AppLoad sends 32-byte *user input* messages: the pen (press, update,
  release, with pressure 0..100), touches (with an id), keys - the type
  folio's as `INPUT_BTN_*` and AppLoad's own on-screen keyboard's as
  `INPUT_VKB_*`, both with Qt's key code - and rotation changes;
- coordinates are in the framebuffer's own pixels whatever AppLoad does to
  show it (it centres it, or scales it if the app allows), so the client
  never translates.

A quirk of AppLoad's own C++ client, worth knowing if anyone copies it: it
makes the socket non-blocking with `fcntl(fd, ...)` *before* `fd` is set,
so it never is.

### rmkit

*Removed 2026-10-03 (the owner: "since rmkit does not give us anything we
might as well drop it"): on the Paper Pro rmkit ran only through AppLoad's
qtfb-shim, which turns its framebuffer calls back into qtfb, so it added a
layer and nothing else, and its pen never worked there.  `RMKitPanel.cpp`,
`fetch_rmkit.py`, `-DNEWTON_RMKIT_DIR` and `package.py --rmkit` are gone;
what follows is the study, kept as it was.*

[rmkit](https://github.com/rmkit-dev/rmkit) is "a batteries-included library
for building remarkable apps": framebuffer drawing with the mxcfb update
ioctls (waveform and update mode per update), input from the pen, touch and
buttons (`input::Input`, events marshalled to `SynMotionEvent`/`SynKeyEvent`),
widgets, an on-screen keyboard, fonts (stb_truetype), and a desktop
simulator (`TARGET=dev` writes the framebuffer to a file, `pip install
rmkit-sim` gives the `resim` viewer).

- **Licence: MIT** ("MIT except where noted otherwise", `src/rmkit/README.md`;
  the repository has no top-level LICENSE file).  Using it, and shipping a
  binary built with it, is fine; a binary given to others must carry rmkit's
  copyright notice.  It is not committed here: `tools/remarkable/fetch_rmkit.py`
  fetches a pinned commit.
- **Devices**: the reMarkable 1 and 2 (the 2 through rm2fb) and several
  Kobos.  **Not the Paper Pro**: there is no `/dev/fb0` there, nothing in rmkit
  knows the Paper Pro, and the last commits (July 2025) are keyboard fixes.
  On the Paper Pro it works only under AppLoad's qtfb-shim, as KOReader does.
- It is written in **okp**, a Python-like dialect its own transpiler turns
  into C++; `rmkit.h` is the result in one file.  The transpiler runs on
  Linux (on Windows the header it writes does not compile), so
  `fetch_rmkit.py` is run on Linux or WSL.
- Its reMarkable build is **32-bit only**: ioctl arguments are cast to
  `uint32_t`, which does not compile for aarch64; `fetch_rmkit.py` patches
  `pointer_size` to `uintptr_t` (the only change needed for it to build).
- It opens the framebuffer and the input devices in **static constructors**,
  before `main`, and installs handlers for SIGINT/SIGTERM/SIGABRT/SIGSEGV that
  call `exit()` from the handler - which on a SIGTERM aborted newton's exit in
  the spike ("recursive_mutex lock failed").  So it cannot simply be linked
  into every newton: it is an option of the configure, a second binary.

**Verdict.**  rmkit is usable and was used (below), but on the Paper Pro it
only adds a layer: rmkit's fb calls are turned back into qtfb by the shim,
its 32-bit assumptions need patching, it grabs the devices at load time, and
its signal handling fights newton's.  newton's window wants a framebuffer,
the pen and the keys - exactly what qtfb gives - and the Newton has its own
on-screen keyboard and widgets, so rmkit's UI is not needed.  The port
therefore **talks qtfb directly by default** and keeps an rmkit panel beside
it for the reMarkable 1 and 2 (where rmkit's framebuffer is the real one)
and as a cross-check on the Paper Pro.

## The design

A new host backend beside `win32/` and `x11/`, the reconstruction untouched:
`host/HostWindow.h` is answered by `src/host/remarkable/HostWindow.cpp`
(chosen by `-DNEWTON_HOST_WINDOW=remarkable`) over a small panel interface,
`remarkable/Panel.h`, with two implementations:

- `QTFBPanel.cpp` - qtfb as above; it asks for a framebuffer exactly the size
  of the scaled display (*custom initialise*), so AppLoad centres it;
- *(removed 2026-10-03)* `RMKitPanel.cpp` - rmkit's `framebuffer::get()` and `ui::MainLoop::in`
  (built only with `-DNEWTON_RMKIT_DIR`): the image centred on rmkit's
  framebuffer, the Wacom events as the pen, the button device's Linux key codes
  as keys.

Which one: `NEWTON_RM_PANEL_KIND=qtfb|rmkit`, else qtfb when `QTFB_KEY` is
set (started by AppLoad), else rmkit if built in; none, and newton runs
headless as on any host without a window.

**The screen.**  The Newton's display is 8-bit grays (0 white..255 black) of
any size (`--display WxH`).  The window keeps the grays it last sent and
each thirtieth of a second sends only the rectangle that changed, written into
the panel at an integer scale as RGB565 grays (the colour panel shows them
as grays):

- **scale**: `--scale n` if more than 1, else the largest that fits the panel -
  the MessagePad's 320 x 480 at 4x on 1620 x 2160 (1280 x 1920, a margin of 170
  and 120), `--display 540x720` filling it exactly at 3x, `--display 405x540`
  at 4x (a Newton screen of another size is a supported thing now - ctest
  `host.NewtonBigScreen`); the Move's 954 x 1696 (`/proc/device-tree/model`,
  or `NEWTON_RM_PANEL=WxH`) gives 320 x 480 at 3x;
- **waveforms**: the pen down - the fast one (qtfb *fast*, rmkit DU), so live
  ink follows the pen; otherwise the gray UI one (no flash); after the pen
  has been up and the screen still for `NEWTON_RM_SETTLE` ms (600) the area
  drawn fast is sent again in the gray waveform; after `NEWTON_RM_FULL`
  screens' worth of change (4; 0 never) one full flashing refresh clears the
  ghosts; the first picture is a full refresh.

**The pen** is the Newton's pen through the same shims as the mouse on the
desktop (`HostWindowPenDown/Move/Up`, the host tablet, the calibration);
pressure, tilt and hover are not used - the Newton's resistive tablet had
none.  **Touch** is the pen too (a tap or a drag with one finger, as on a
MessagePad's resistive glass; `NEWTON_RM_TOUCH=off` ignores it), with palm
rejection: a touch counts only with the Marker away - not down, and not
within `NEWTON_RM_TOUCH_HOLDOFF` ms (800) of its last event - and a second
finger ends the first one's stroke and nothing is the pen again until
every finger is off the glass.  Since 2026-12-04 the devices are asked too
(see "Palm rejection" below).  The Marker arriving while a finger is the
pen takes over.  **Keys**: the type
folio and AppLoad's on-screen keyboard arrive as Qt key codes, the button
device (rmkit) as Linux key codes; both are turned into the Windows virtual
key codes `host/HostKeyboard.cpp` maps to the Newton's.  AppLoad sends Qt's
`key()`, the symbol typed (Shift+1 is `!`), with the Shift key's own press
around it, so each symbol is mapped to the US key that types it and the
Newton's Shift does the rest (a newer AppLoad's way; the folio is read
directly: below).  The Newton's own
on-screen keyboard works as on a MessagePad, with the pen.  The power key
is mapped to F12, the Newton's power switch - though under AppLoad xochitl
probably keeps it (to be seen on the device).  **Closing**: AppLoad's drag
down from the top centre closes the socket; newton ends the run as a closed
window does.

**Settings while it runs**: Prefs' Screen page (`docs/host-settings.md`;
beaming over the network on the Host page) switches the ink's pen waveform (`NEWTON_RM_INK_MODE=ufast`'s), a finger as
the pen (`NEWTON_RM_TOUCH`'s) and beaming over the network, and has a Clear
ghosts button; the environment variables still set where newton starts.

**The pen read directly** (`NEWTON_RM_PEN=evdev`, `package.py`'s default).  AppLoad forwards the Marker through xochitl's event loop, which
each of newton's updates keeps busy redrawing the window, so its points
come late and bunched: in a pen log of 2026-10-02 about 930 of 1080 gaps
were under 1 ms at ~400 events a second, and the Newton, sampling the
latest point 80 times a second, drew each bunch as a straight jump - jagged
handwriting.  Read from `/dev/input/event2` the gaps were mostly the
Marker's own 1-5 ms (446 of 879, against 60 of 781 through AppLoad).  But
the device's points are the panel's, and AppLoad does not always show the
framebuffer square on the panel (v0.4.2 with the folio: turned and scaled
into a portrait area in the middle), so the map is learnt
(`remarkable/PenFit.h`, ctest `host.PenFit`): each stroke's first and last
points are the same place in both streams, an affine map is fitted by
least squares to the last eight such pairs once three off a line agree
within 24 pixels, and from then on each stroke is the device's; until then,
and again from scratch when a pair disagrees (the tablet turned), AppLoad's
own points are the pen.  The log says "the pen's map learnt" and "dropped".

**The type folio.**  Its keyboard is `rM_Keyboard` on the pogo connector
(`/dev/input/event4` on the owner's tablet, language `US` in its sysfs
node), there only while the folio is attached.  The tablet's AppLoad
(February 2026 firmware) forwarded none of its keys to newton - AppLoad
passes keys only when its window has Qt's keyboard focus - so newton reads
the device itself (`remarkable/Folio.cpp`, Linux key codes through
`remarkable/LinuxKeys.h`) and takes it for its own (EVIOCGRAB) so xochitl
underneath does not type as well; it is looked for again every second while
the folio is away.  `NEWTON_RM_KEYBOARD=off` leaves the keys to AppLoad,
`NEWTON_RM_KEYBOARD_GRAB=0` reads them without taking them.  The Hall
sensors (`/dev/input/event1`) say how the folio lies: with it attached and
in typing position switch 15 (`SW_MACHINE_COVER`) is on and `SW_LID` off;
what the other positions read is still to be logged (`evtest`).

**Rotation.**  The tablet's interface turns to landscape with the folio.
The owner's AppLoad is v0.4.2 (`appload.so` of 2026-03-21, on software
3.25.1.1), from before AppLoad knew about rotation: its full-screen window
stays portrait-shaped and is scaled to the landscape screen's height, so
newton's picture is a portrait area in the middle of the screen.  A
landscape framebuffer did not help (tried 2026-10-02): AppLoad fitted the
2160 x 1620 picture into that portrait window, smaller still, and scaling
each update slowed it enough to hold up newton's socket - the pen's events
then came in bunches of twenty after 55 ms gaps (the pen log's
timestamps), and the Newton, sampling the pen at its own pace, drew
straight segments (jagged ink).  So newton stays portrait by default.  The
framebuffer's size is fixed once it is asked for (AppLoad refuses a second
initialise of another size), so the shape is chosen as newton starts
(`HostWindowPreferredDisplay`): `NEWTON_RM_ORIENTATION=portrait` (the
default), `landscape` (`--display 810x1080` becomes 1080 x 810, asked for
as 2160 x 1620 at 2x, the Newton booted in orientation 1), `auto`
(landscape while the folio is attached) or `appload` (below).

AppLoad v0.6.0 (2026-09-19; the owner's tablet since 2026-10-03, on
software build 20260827 - the update was needed for it) turns a running
application with the interface, and `package.py` packages for it by
default (`--old-appload` for an earlier one): the manifest's
`supportsRotation` and `NEWTON_RM_ORIENTATION=appload`.  AppLoad then shows the framebuffer square
on the glass however the tablet is held, hands pen and touch points back in
the framebuffer's pixels, and sends the rotation (`MESSAGE_DEVICE_STATE_INIT`/
`_CHANGED`: 0 upright, 1 its interface a quarter left, 2 right, 3 upside
down).  The window passes it on (`host/HostOrientation.h`): the kernel
services task sends `hostDisplay:Turn` to the newt world, which calls the
ROM's `SetScreenOrientation` when the Newton's screen is the other shape -
landscape 1 for a quarter left, 3 for right, back to the portrait it booted
in (2) upright or upside down - so the root view and the applications are
laid out again as the Rotate button lays them out.  The window, which looks
at the display's shape every round, draws the turned display into its image
turned to match (`remarkable/PanelTurn.h`, ctest `host.PanelTurn`) and turns
pen points back; `NEWTON_RM_TURN_FLIP=1` swaps the two sideways turns
should they come out upside down (worked out from AppLoad's source; on the
owner's tablet the folio's landscape came out the right way up).  The Newton turned by its own Rotate button is drawn
sideways, as on a MessagePad.  `HostDeviceRotation(r)` asks the same from a
script (ctest `host.NewtonRotation`, `demo/rotation.ns`).

**Sound**: the tablet has no loudspeaker; the null backend (silent) as on any
host without one.  **Storage**: `--store /home/root/newton-data/internal.store`
(the sparse flash file, 64 MB by default); the log beside it; printing
(`--print-dir`) writes PNGs there too.  **Network**: the host's own TCP/IP
over Wi-Fi as on the desktop - the NIE, NetHopper, IPP printing (when
`avahi-browse` is missing or finds nothing - the tablet has none, so no printer was found
on it until 2026-10-14; since then it finds the owner's HP and prints to it - the mDNS question of
`print/host/dnssd/HostDNSSD.cpp` finds them); the serial
port is TCP 3679, so **a desktop docks with the tablet over the network**
(`tools/dock/dock.py --connect <tablet>:3679`, NCU/NCX the same way), and
`--ir-lan` beams to and from desktop newtons on the same Wi-Fi.  (3679 then
listens on the tablet's network: fine at home; say so in the run script's
comments if it is ever offered to others.)  **Launching**: an AppLoad
application directory - `tools/remarkable/package.py`.

## The build

Release builds for the tablet are made by GitHub's runners
(`.github/workflows/release.yml`, `docs/releases.md`); by hand:

Cross-compiled from any machine with zig (0.16 here, on Windows):

    cmake -G Ninja -S src -B tmp/build-rmpp
          -DCMAKE_TOOLCHAIN_FILE=<repo>/src/cmake/zig-aarch64-linux.cmake
          -DCMAKE_BUILD_TYPE=Release -DNEWTON_HOST_WINDOW=remarkable
          -DNEWTON_HOST_NEWTONSCRIPT=<repo>/build/host/host/newtonscript.exe
          -DNEWTON_ROM_BUILD=<repo>/build/MP2x00US
    cmake --build tmp/build-rmpp --target newton romsrc

- `src/cmake/zig-aarch64-linux.cmake` sets `CMAKE_SYSTEM_NAME Linux`,
  `ZIG_TARGET aarch64-linux-gnu.2.31` (the glibc floor - 2.31 is far below the
  tablet's 2.39; zig links its libc++ statically, so the program needs the C
  library alone), `-fsigned-char`, and **PIE** (below).
- A cross build cannot run its own `newtonscript` to compile `romsrc/` into
  the object file, so `-DNEWTON_HOST_NEWTONSCRIPT` names one built for the
  build machine; without it the object file is not built and one is copied
  from a native build.  **The object file is host-independent**: the one the
  cross build made is identical, byte for byte, to the Windows build's.
- With rmkit: `python3 tools/remarkable/fetch_rmkit.py -o tmp/rmkit` (Linux
  or WSL), then `-DNEWTON_RMKIT_DIR=<repo>/tmp/rmkit`.
- The official reMarkable SDK (a Yocto toolchain for x86-64 Linux hosts) would
  do as well under WSL; zig was chosen because it is already the project's
  toolchain and runs on Windows.

What the cross build found (all fixed on the branch):

1. **Host natives taken for ROM natives.**  zig links a non-PIE aarch64
   program at 0x200000, so newton's own functions sit below 0x02000000 - and
   `frames/NativeFunctions.h`'s `kROMCodeLimit` says a native function
   pointer below that is a ROM jump-table address.  Every host native was then
   "not reconstructed" (`[frames] native not reconstructed: funcPtr
   0x014c5224`), and the boot went wrong (a To Do roll-over alert over
   Welcome).  Windows' image base (0x140000000) and a distribution compiler's
   PIE on x86-64 Linux are far above it, which is why this had not shown.
   The toolchain file builds PIE.  (A non-PIE build for any host - a static
   x86-64 Linux link, say - has the same trap; a check at start-up, or
   telling host pointers by something other than their value, would close it
   for good.)
2. **`<thread>` after the Newton headers**: on a case-insensitive file
   system libc++'s Linux locale support finds `src/intl/Locale.h` for
   `<locale.h>` - a cross build *for Linux on Windows* is the first to see
   it.  `host/newton.cpp`'s malloc-statistics thread is a `pthread` now.
3. `mallinfo2` is glibc 2.33's: older glibc gets `mallinfo`.
4. `char` is unsigned on aarch64.  Booting to Setup with
   `-funsigned-char` gave the same screen, byte for byte, as with
   `-fsigned-char`; the toolchain keeps `-fsigned-char` anyway, since every
   other host the reconstruction runs on has a signed `char` (see
   `docs/host-macos.md`).

### TLS on the tablet (2026-12-04)

The tablet has OpenSSL 3 of its own (`/usr/lib/libssl.so.3`,
`libcrypto.so.3`: 3.5.7 on the Move's OS 6.0.112) and a CA bundle
(`/etc/ssl/certs/ca-certificates.crt`, 120 certificates). So the cross
build links newton against those libraries by name, and nothing is
installed on the tablet. This gives the tablet ipps:// printers and the
Mail transport, whose servers need TLS (`docs/comms/mail.md`).

- `tools/remarkable/openssl-arm64.sh [dir]` fetches Ubuntu's arm64
  `libssl-dev` and `libssl3t64` (`libssl3` before Ubuntu 24.04) from
  Launchpad over https, unpacks them
  (no root, no apt architecture added) into `tmp/openssl-arm64`, and
  prints the CMake options:

      -DOPENSSL_ROOT_DIR=<dir> -DOPENSSL_INCLUDE_DIR=<dir>/include
      -DOPENSSL_SSL_LIBRARY=<dir>/lib/libssl.so -DOPENSSL_CRYPTO_LIBRARY=<dir>/lib/libcrypto.so

  - `OPENSSL_ROOT_DIR` is what makes `src/CMakeLists.txt` look for
    OpenSSL in a cross build at all.
  - The three files are given directly because the toolchain's find-root
    mode would look for them only under a target root.
- newton asks only for `OPENSSL_3.0.0` symbols (`readelf -V`). OpenSSL keeps
  one ABI across 3.x, so 3.0's headers serve the tablet's 3.5.
- Ubuntu's libcrypto wants glibc 2.34 (`dlopen@GLIBC_2.34`), above the
  build's 2.31 floor. A cross build therefore links with
  `--allow-shlib-undefined` (`print_host_tls`): only the shared library's
  own references are left to the device, where its own libcrypto answers
  them. newton itself still needs no glibc above 2.30.
- Without these options the cross build has no TLS (`NEWTON_HOST_TLS` OFF),
  as before: no ipps, and the Mail panel's Test says so.
- The release workflow's reMarkable job passes them (2026-12-13), and fails
  if newton comes out without `libssl.so.3`.

## Tools (`tools/remarkable/`)

| | |
|---|---|
| `rmprobe.c`, `build_probe.py` | the probe: the system, C library, display devices, input devices (with ranges) and AppLoad; `--events S` prints raw input events, `--qtfb S` (from AppLoad) shows a gray ramp and a checkerboard and draws the pen as dots, printing each event and how soon the dot was sent. `build_probe.py -o OUT` builds `OUT/rmprobe` and the AppLoad app `OUT/rmprobe-app/` |
| `qtfbserver.py` | a stand-in for AppLoad's qtfb server on any Linux, so the window can be tested without a tablet: runs a program with `QTFB_KEY`, counts updates by waveform, and carries out steps (`quiet:S`, `snap:FILE.png`, `tap:X,Y`, `stroke:...`, `key:CODE`, `gray:X,Y,W,H,MIN`) |
| `fetch_rmkit.py` | rmkit at a pinned commit, okp from PyPI (no pip), `rmkit.h` made and patched for 64 bits, stb beside it |
| `rmthreads.sh` | each thread of a running process, its CPU time and context switches per second over a window ("Battery life", below) |
| `package.py` | the AppLoad application directory: `newton`, the object file, `run.sh`, `external.manifest.json`, `icon.png`; `--rmkit` for the rmkit variant (`LD_PRELOAD` the shim, as KOReader's manifest does) |

## What the spike showed

All from the branch `rmpp`, built on the Windows machine.

1. **The cross build** links (`file`: ELF 64-bit LSB pie executable, ARM
   aarch64), 37 MB unstripped.
2. **On the tablet, headless** (copied to `/home/root/newton/`, run over SSH,
   no display touched):

        cd /home/root/newton
        ./newton --objects romsrc-objects.bin --display 320x480 --erase \
            --store newton.store --headless 150 --script snap.ns

   with `snap.ns` waiting for the Setup assistant and taking
   `ScreenSnapshot` eight seconds later: the run ends 13 s after it starts
   (eight of them the script's wait, two its quit), and the PGM is
   **identical to the Windows build's** (`cmp`).  The non-PIE build reached
   Welcome with the To Do alert over it and a script exception; the PIE one
   is clean.
3. **Under qemu-user with the qtfb stand-in** (WSL; `qemu-aarch64-static`
   and Ubuntu's arm64 `libc6` unpacked into a directory with `dpkg-deb -x`,
   nothing installed):

        python3 tools/remarkable/qtfbserver.py --socket /tmp/newton-qtfb.sock \
            --step quiet:6 --step snap:welcome.png --step tap:1174,1874 \
            --step quiet:6 --step snap:calibrate.png --step gray:0,0,1280,1920,100 -- \
            ./qemu-aarch64-static -L sysroot ./newton --objects romsrc-objects.bin \
            --display 320x480 --erase --store s.store

   `[host] reMarkable: the display at 4 x on qtfb, 1280 x 1920 at 0,0`;
   Welcome in the shared memory; the tap at Continue (the display's 293,468
   times four) went through qtfb's pen messages and the calibration screen
   came up.  The calibration target blinks, so the stand-in saw an update a
   second until the end (`ui 295`) - on e-ink, a small partial refresh.
4. **rmkit through AppLoad's own qtfb-shim** (the tablet's
   `/home/root/shims/qtfb-shim.so` and `libstdc++` copied into the qemu
   sysroot): `-E LD_PRELOAD=qtfb-shim.so -E NEWTON_RM_PANEL_KIND=rmkit
   -E QTFB_SHIM_MODE=RGB565`: rmkit found a 1620 x 2160 16-bit "framebuffer",
   newton put the display at 4x at 170,120, and Welcome was in the shared
   memory; the input shim could not find the tablet's input devices under
   qemu (expected).  On SIGTERM rmkit's signal handler aborted the exit (see
   rmkit above).

5. **Against the tablet's own AppLoad** (xovi started with
   `/home/root/xovi/start`, which restarts xochitl - the owner's go-ahead
   given): newton run over SSH with a made-up `QTFB_KEY` connected to
   `/tmp/qtfb.sock`, and xochitl's journal (`journalctl -u xochitl`) shows
   AppLoad taking it: `Client is connecting in 3 mode. Resolution is set to
   1280x1920`, `Defined SHM (4915200 bytes)` - the message layouts are right.
   Its updates were refused ("Could not find the framebuffer to act upon"),
   as they must be: AppLoad shows a framebuffer only in a window it opened
   itself for an application started from its launcher.  So putting newton
   on the glass takes one tap in xochitl's UI, which is the owner's (below):
   nothing here reads xochitl's screen or injects input into it, since both
   could reach the owner's documents.

6. **On the glass, with the owner's hand** (2026-10-02, xovi started by
   `/home/root/xovi/start`; the apps launched from AppLoad by the owner):
   - **rmprobe**: the Marker reaches a qtfb application - 3,471 pen
     messages (press/update/release, pressure 100) in one 30 s session, each
     dot sent 0.05-0.1 ms after its message arrived; a finger arrives as
     touch messages with an id per finger.  (A first run drawn with a finger
     had only touches, which is what made the evdev route look necessary;
     it stays as `NEWTON_RM_PEN=evdev`.)
   - **Newton (qtfb) at 2x** (`--display 810x1080`): the owner went
     through Welcome, the pen calibration, Setup and wrote in the Notepad -
     152 strokes.  The Marker arrives at **about 400 events a second**
     (median over strokes 383/s).  From a pen event to the update that
     carries its ink: **median 48 ms, 90th percentile 58 ms** (529 ink
     updates; p10 4 ms, worst 263 ms), about 17 ink updates a second while
     drawing.  That is newton's share; the panel's fast waveform adds its
     own.  The ~50 ms is the reconstruction's inker cadence (the ROM's
     tablet driver samples at its own rate, `fSampleRate` 0xb400, and the
     inker draws a batch at a time), not the window, which looks every 8 ms
     with the pen down - the place to look if the owner finds ink sluggish.
   - **Newton (qtfb) at 1:1** (`--display 1620x2160`, the panel's own
     pixels): boots and takes the pen (Continue, the calibration targets),
     but the Newton's fonts are 9-12 px, which at 229 dpi is 1.0-1.3 mm
     (about 3-4 pt), and a 13 px button is 1.4 mm across - the MessagePad's
     screen was about 100 dpi.  2x (`810x1080`, ~115 dpi) is about the
     original's size; 3x (`540x720`) and 4x (`320x480`, the MessagePad's own
     layout) are larger still.  The AppLoad apps: "Newton" (1:1, what the
     owner asked for), "Newton 2x", "Newton (rmkit) 4x"; each keeps its own
     store and calibration in `/home/root/newton-data/<app>/`.
   - **Newton (rmkit) 4x**: draws (Welcome at 4x, centred), ends cleanly on
     AppLoad's close, but **no pen events reached it** in a 7-minute run:
     the shim's emulated digitiser (`QTFB_SHIM_INPUT_MODE=NATIVE`) and
     rmkit's Wacom reader do not agree yet - to be looked at; the qtfb
     panel is the one that works.
   - The power button: the tablet sleeps (xochitl: display DeepSleep) and
     newton's power key mapping puts the Newton to sleep with it; on waking
     AppLoad closed the app (newton ended cleanly).

### Lag and full-screen redraws (2026-10-02)

The owner, after the first sessions: "significant lag when drawing and lots
of full screen redraws".  What the trace of the 2x session (152 strokes,
24 screens' worth of change) and the code say:

- **The Newton's own ink is 20 times a second, by design.**  The ROM's
  tablet driver wakes the inker only when the pen goes down
  (`TResistiveTablet::TabPenEntry` is the only caller of
  `TBCWakeUpInkerFromInterrupt` - `analysis/xrefs.py`); after that the
  inker reads the samples and draws the live ink on its 50 ms idler
  (`TInker::MainConstructor`, `InitIdler(50, kMilliseconds)`).  The host
  does the same, faithfully - hence the median 48 ms from a pen event to
  the update carrying its ink, ~17 ink updates a second.  The MessagePad's
  LCD showed the same cadence.
- **The window changed the waveform at every pen-down and pen-up** (fast
  with the pen down, gray otherwise - some 300 changes in the session) and
  AppLoad applies the waveform to its whole window: the likely full-screen
  redraws.  It also asked for a flashing full refresh after every 4
  screens of change (about 5 in the session), and sent the stroke's area
  again in gray after each stroke.
- **The transport**: AppLoad's window is a `QQuickPaintedItem`; an update
  rectangle repaints only that rectangle of its image, but the waveform is
  a property of the whole window (`refreshMode`, applied by xochitl's EPD
  scene graph).  rmkit on the Paper Pro goes through AppLoad's qtfb-shim,
  which turns rmkit's mxcfb updates into the same qtfb messages (DU ->
  fast, GC16 -> content, GL16 -> ui, A2 -> animate) - so rmkit cannot do
  better than the direct qtfb client; it adds the shim and its own pen
  path.  Below AppLoad there is only xochitl's private EPD scene graph
  (`libqsgepaper.so`) over DRM, which no third-party program drives
  (KOReader too runs through the qtfb-shim).

What changed (`src/host/remarkable/HostWindow.cpp`):

- **One waveform**: `NEWTON_RM_WAVEFORM=fast` (the default) sends every
  update in the fast black-and-white waveform and never changes it; `=ui`
  the gray one throughout; `=switch` the old behaviour.  The Newton's
  screen is mostly black and white; its few grays (dithered patterns)
  come out as black or white in the fast waveform.
- **No automatic full refresh** (`NEWTON_RM_FULL=0`); AppLoad's five-finger
  tap clears the ghosts when wanted.
- **The pen overlay** (`NEWTON_RM_PEN_OVERLAY=1`, a host DEVIATION in
  effect, though none of the Newton's code changes): the window draws the
  pen's line on the panel itself from each pen event and sends that small
  rectangle at once, so ink follows the Marker by the panel's own time
  rather than the inker's 50 ms; the Newton's ink lands on top of it.  A
  tap draws nothing (only after two display pixels of movement); whatever
  the Newton did not ink - a drag across a button - is put back from its
  display `NEWTON_RM_OVERLAY_HOLD` ms (400) after the pen lifts.  Its
  points go through the store's pen calibration (Align Pen) as the tablet
  driver's samples do (`HostTabletCalibrated8`, then
  `PanelTurn::ImagePoint8` back to the image): drawn at the pen's raw
  place, with the Move's store calibrated about 1% narrower than the
  factory's, the overlay and the Newton's ink matched at the left edge and
  lay ~10 of the Move's dots apart at the right, the overlay staying until
  the writing was tidied - every stroke drawn twice there (found and fixed
  2026-12-18; Newton's own picture, `kill -USR2`, was clean).
  Since 2026-12-20 the line is drawn from the Newton's own samples
  (`HostTabletNextSample`), not from each pen event: the Move's pen sends
  four or five events to each of the Newton's 80 samples a second, and on a
  quick, tight curve (the bottom of an e) the ink's straight pieces from
  sample to sample cut across where the events' line went round - up to
  2.25 display pixels apart, two lines with a gap until the writing was
  tidied (seen on the glass with `kill -USR2`'s `panel-N-glass.pgm`).  The
  line is now the ink's own, at most a sample's interval (12.5 ms) behind
  the pen, and a lift too short for a sample to see (the Move's pen makes
  some of 0-10 ms) is no break in it, as it is none in the ink.  A tap
  still draws nothing: the pen's events decide whether the line is wanted.
  And it is drawn as the ink is, pixel for pixel: the samples rounded as
  the inker rounds them, joined by the inker's own line
  (`InkerLineSpans`, which `InkerLine` uses) with the live ink's pen size
  (nothing while it is 0: the stroke world has had the inker stop inking
  the stroke, `InkerOff`), each pass of the window one update.  The Newton's ink then
  finds every pixel already on the glass and is not sent (`PaintInk`
  answers what went darker).  Sent anyway, a pixel or two wider than the
  line, its update came over the line's while that was still under way on
  the panel and left the dots at its edge paler: a line, a gap, a line
  until the writing was tidied (2026-12-20: gone with
  `NEWTON_RM_PEN_OVERLAY=0`; holding the ink 200 ms instead showed every
  letter thicken after it was written).
- **rmkit's pen** works: rmkit leaves `eraser` at -1 until a rubber or
  side-button event, so `eraser == 0` never held and no pen ever went
  down; and rmkit's reMarkable build turns the digitiser's axes for the
  reMarkable 2, which the window turns back on a Paper Pro (the device
  tree says Ferrari/Chiappa; `NEWTON_RM_RMKIT_AXES=rm2|native`).
- The trace prints a line a minute: updates by waveform, whole-screen
  updates, waveform changes, full refreshes, overlay updates, strokes.

### chiappa: what lies below AppLoad

[gitman-101111/chiappa](https://github.com/gitman-101111/chiappa) (MIT,
2026) documents the **Paper Pro Move** (chiappa, i.MX 93) for running other
Linux distributions on it.  Read for this port (nothing copied):

- The panel is ordinary DRM/KMS (`/dev/dri/card0`), but **the waveform is
  the frame sequence**: a software TCON in the vendor's `libqsgepaper.so`
  (`EPFramebufferSwtcon`, a phase-generator thread at 85 Hz over the
  `.eink` waveform files and `colortable_*`/`ct33_*` LUTs) writes a run of
  specially formatted frames per update; raw scanout shows nothing.  There
  is no kernel EPDC and no out-of-band waveform ioctl - so nothing like the
  reMarkable 1/2's mxcfb `SEND_UPDATE`, and no lower-level route than a
  process that owns `libqsgepaper` (xochitl, or a replacement).
- Their way to a display without xochitl is `einkbridge`: a Qt Quick app on
  the vendor `epaper` QPA plugin (exclusive: xochitl must be stopped -
  `/tmp/epframebuffer.lock`), exposing an rm2fb-style shared memory and
  socket, with per-region refresh modes through xochitl's QML type
  `EPScreenModeItem`: **Pen**, Mono, Animation, UI, Content.  The pen mode
  has its own LUT (`ct33_pen.bin`, "optimised for pen input").
- So: AppLoad's qtfb is the same engine one layer up (AppLoad's QML sets an
  `EPScreenModeItem`-like mode on its window from qtfb's refresh mode); a
  standalone newton-over-`libqsgepaper` would be a kiosk that stops xochitl
  - possible later, but not obviously faster.  The useful find is the
  **pen mode**: qtfb's five refresh modes in AppLoad's patch are, in order,
  most likely Pen, Mono, Animation, Content, UI, so qtfb's *ufast* (0) is
  the pen waveform - `NEWTON_RM_INK_MODE=ufast` uses it for everything the
  window sends fast (the "Newton (pen mode)" app).  Their notes are for the
  Move; the Paper Pro (ferrari) has a different panel bridge
  (`rm-cumulus-bridge`, DSI) under the same vendor library.

### Handwriting (2026-10-02)

The owner wrote "the quick brown fox" a few times in the Notepad (the
printed letter set, so Rosetta reads it; their letters about 24 display
pixels tall, a stroke about 22 tablet samples - a MessagePad's size).
What was read, from the Notes soup of the tablet's store and from replays
of the recorded pen (`demo/penreplay.ns`) over a copy of the store from
before the session, same calibration:

| | 1st | 2nd | 3rd |
|---|---|---|---|
| tablet, pen cut to whole pixels (the first build) | the q vK brow a 6 | the q uiJ\ brown F 0 X | - |
| tablet, pen in eighths of a pixel | the quik brows fox | \*s quiz x brow a 80 l | \*s } uiJ\ brow zx |
| desktop replay, eighths | the quizt brows fox | As quizt brow a Q | As quizt brows 6OX |
| desktop replay, cut to whole pixels | the q a\* brows fox | As x brow T ... | (garbled) |

- **Ours, fixed**: the window gave the Newton the Marker in whole display
  pixels; at 2x that threw away the sub-pixel position the MessagePad's
  resistive tablet always delivered, and Rosetta read markedly worse
  (rows 1 and 4).  The pen now reaches the tablet driver in eighths
  (`HostTabletRawPenDownFine`), row 2.
- **The rest is the recogniser's**, not the tablet path: the desktop replay
  of the same strokes reads as the tablet does (rows 2 and 3 differ only
  where the 80 Hz sampler caught the pen at other moments).  Whether that
  is Rosetta's own accuracy on an untrained hand or a difference in the
  reconstruction needs the real ROM as an oracle - the same pen log fed to
  Einstein running the MP2x00 ROM - and the tablet's sample rate checked
  against the ROM's TResistiveTablet (the host samples at 0xb400 ticks, 80
  a second).  *(2026-11-29: a difference in the reconstruction -
  `ApproxFixATan2Cycles`, found by running the ROM's code on recorded
  strokes; `docs/work-log.md`.  Eighths are also not what the driver keeps
  at 810 x 1080: `RawPerPixel` is two readings to the pixel there.)*
- The long rising line no longer crashes (the shape recogniser fix; the
  session's 70 strokes ended normally).

### Watching a tablet one cannot see

The window traces itself for this (`run.sh` turns both on):

- `NEWTON_RM_TRACE=1`: every update (waveform, rectangle in display
  pixels) and for each stroke a line like `[rm] stroke: 0.40 s, 21 pen
  events (52 a second), 7 ink updates; pen to update min 8.8 median 57.6 max
  57.8 ms` - how fast AppLoad delivers the pen and how long newton takes from
  a pen event to the update that shows its ink (its share of the latency;
  the panel's own waveform time comes after).  While the pen is down the
  window polls every `NEWTON_RM_INK_FRAME` ms (8) instead of
  `NEWTON_RM_FRAME` (33).
- `kill -USR2 <newton's pid>` writes the display as it is to
  `$NEWTON_RM_SNAPDIR/panel-N.pgm` (`/home/root/newton-data/`): what newton
  handed the panel; and, since 2026-12-20, `panel-N-glass.pgm`, the panel's
  own image at its size (954 x 1692 on the Move at scale 3): what is on the
  glass, the pen's line and the ink held while writing included - a
  screenshot of the tablet, taken from the desk while someone writes
  (`kill -USR2` in a loop over ssh).
- A NewtonScript file at `/home/root/newton-data/script.ns` is run at boot
  (`--script`), for tests that need no hand.

## On the device

**The battery** (2026-10-14): the Newton's `BatteryStatus` is the
tablet's, read from `/sys/class/power_supply` like any Linux host's
(`power/host/HostBattery.h`), the battery found by its `type` rather than
a name. The owner's tablet has:

| Supply | Type | What it is |
|---|---|---|
| `max1726x_battery` | Battery | the fuel gauge: `capacity`, `status`, `voltage_now` (two cells, ~8.7 V), `current_now`, `temp` - **the one read** |
| `max77963-bat` | Battery | the charger's view of the cells: no capacity, so passed over |
| `max77963-charger` | USB | `online` while plugged in - the mains |
| `max77963-adcin`, `max77963-sys` | Unknown | voltages only |
| `elants-marker-battery`, `nfc-marker-battery` | Wireless | the Marker's battery; `nfc-` is `online` while the pen is docked - **not the mains** (a supply with a `capacity` of its own is something's battery, so it is not counted) |

Run there headless (a copy in a scratch directory with its own `--store`,
`--script` printing `BatteryStatus(0)`'s slots): 98%, 8.77 V, mains yes,
`fastCharging`, 0.178 A charging, 27 C - as sysfs said. The tree is a case
of `power.PowerManager`.

What only the tablet can tell: the picture on the glass, the waveforms'
look and speed (is live ink quick enough?), the pen's coordinates through
AppLoad, the folio's keys, what the power button and sleep do, and whether
the Marker's palm rejection makes touch-as-pen unnecessary.

Prepared (in `tmp/rmpp-app/` of the branch's build; remade by the commands in
"The build" and `package.py`): `newton/` (qtfb), `newton-rmkit/` and
`rmprobe-app/`.

1. Copy them into AppLoad's application directory (only there and
   `/home/root/newton-data` are written):

        scp -r tmp/rmpp-app/newton tmp/rmpp-app/newton-rmkit tmp/rmpp-app/rmprobe-app \
            root@10.11.99.1:/home/root/xovi/exthome/appload/

2. Start xovi: triple-press the power button (xovi-tripletap) - this
   **restarts xochitl** - or `ssh root@10.11.99.1 /home/root/xovi/start`.
   `ls /tmp/qtfb.sock` then shows AppLoad's socket.
3. Open AppLoad from xochitl's menu; tap **rmprobe**, draw with the Marker for
   30 s; the gray ramp shows how the panel renders the Newton's grays and the
   dots how fast the fast waveform follows the pen.  Send back
   `/home/root/rmprobe-qtfb.log` and a photo.
4. Tap **Newton**: Welcome at 4x.  Tap Continue with the Marker, calibrate
   (hold on each X until it darkens), go through Setup, then open the
   Notepad and write a word.  Photos of Welcome and of the written word, and
   `/home/root/newton-data/newton.log`.  Close it with a drag down from the
   top centre of the screen.
5. The same with **Newton (rmkit)** (it shares the store).
6. Optional: `./rmprobe --events 15` over SSH while drawing, touching and
   typing on the folio - the raw event streams.

**Sleep while developing.**  The tablet sleeps (and drops its USB network)
soon after use.  For the test sessions, with the owner's agreement,
`/home/root/.config/remarkable/xochitl.conf` was given
`IdleSuspendDelay=3600000` (an hour) and `LightSleepEnabled=false`, and
xochitl restarted with `/home/root/xovi/start` (2026-10-02, 08:15); the
original is kept at `/home/root/newton-data/xochitl.conf.before-sleep-change`.
To undo: copy it back over `xochitl.conf` and run `/home/root/xovi/start`
again (or reboot; the setting is the file's).

**Pen logs.**  (From 2026-12-04 `run.sh` also copies the store as it was
at the start to `store-<stamp>.store`, the pen log's stamp, the last ten
kept; with the Developer panel's "Log handwriting" each word read is in
the log on the same clock: `docs/recognition/README.md`, "Tracing a
session".)  Each app's `run.sh` records the pen the Newton is given to
`/home/root/newton-data/<app>/pen-<date>-<time>.log` (`NEWTON_RM_PENLOG`;
"milliseconds what x y", x and y in display pixels to an eighth); on the
desktop `src/host/demo/penreplay.ns` (`HostPenReplay`) plays one back
through the same pen path over a copy of the tablet's store, and
`NEWTON_PENREPLAY_WHOLE=1` cuts the points to whole pixels as the window did
before it passed eighths on.

(From 2026-12-19 strokes made while the mail account's form is open are left
out: `docs/host-settings.md`, "Passwords".)

**Deployed 2026-10-06**: `main` with the handwriting engines (unistroke in the
Handwriting Recognition slip, Setup and Help), cross-built afresh in
`tmp/build-rmpp-main` from this checkout (`tmp/build-rmpp` is configured against
an older worktree, `tmp/wt-rmpp`, and builds that source) and packaged with
`package.py`; only `newton` and `romsrc-objects.bin` changed.  The app as it
was is kept in `/home/root/newton-data/appload-newton-before-20261006` - copy it
back over `/home/root/xovi/exthome/appload/newton` to undo.  The tablet has no
`timeout`; a headless check there is `./newton ... --headless S --script F`.

To remove everything: `rm -r /home/root/xovi/exthome/appload/{newton,newton-rmkit,rmprobe-app}
/home/root/newton /home/root/newton-data /home/root/rmprobe-qtfb.log`.

## The Paper Pro Move (2026-11-29)

A user's Move ("reMarkable Chiappa", i.MX 93, software 3.29.1.0, xovi and
AppLoad) has run v0.0.5 and a build of the branch hwr_changes.

- **The screen**: `--display 318x564 --scale 3` is 954 x 1692 of its 954 x
  1696, two blank rows at the top and the bottom, shown 1:1 - what the Screen
  picker's 3x works out to there.  Nothing was seen cut off, though it is two
  pixels narrower than a MessagePad.  320 x 480 at 3x is 960 wide, and
  330 x 568 at 3x is 990 x 1704: AppLoad shrinks both, the latter by 4%.
  477 x 848 at 2x would be 954 x 1696 exactly and was not tried.
- **The pen**: `Elan marker input`, 6760 x 11960, `/dev/input/event2`.
- **Built on Linux**: "The build" above with the system's python and zig
  0.16.0 (about 4 minutes, less again); the native `newtonscript` first.
  Installed beside the user's own app as `newton-test` (`package.py -o
  .../newton-test --name "Newton Test"`), which gives it a store and a log of
  its own in `/home/root/newton-data/newton-test`; `--scale 3` was added to
  its `run.sh` by hand.  Booted headless there first: 2.2 s to Setup.
- **xovi** is not running after a restart of the tablet (no `/tmp/qtfb.sock`):
  `/home/root/xovi/start`, which restarts xochitl.
- **Closing**: Prefs' Host page, Shut down - the first time it was tried on a
  reMarkable; the log ends "[host] shut down".  AppLoad's drag down from the
  top did nothing.

What was found wrong and is not fixed is in `docs/next-steps.md`, "The
reMarkable's pen and scroll arrows".

## A Newton icon in xochitl's sidebar (planned, 2026-12-04)

**Why AppLoad at all.**  xochitl, the reMarkable's own UI, is one closed
program that owns the panel (DRM, with the e-ink waveforms worked out in its
own user space - "Running third-party programs" above).  reMarkable offers
no app store, no third-party app API and no setting to add a launcher icon,
so another program has nothing to draw on unless xochitl lends it a
framebuffer.  AppLoad, a xovi extension, is what does that: its one entry,
"AppLoad", sits in the sidebar of My files, and each app (a folder in
`/home/root/xovi/exthome/appload/` with `external.manifest.json` and
`icon.png`) is started from that launcher.  The alternative - stopping
xochitl and driving the panel ourselves - means rewriting the waveform
engine and losing the reMarkable UI while newton runs.

**What exists (looked for 2026-12-04).**  Nothing published pins a single
AppLoad app as its own icon, starts one directly or gives it a shortcut:
not AppLoad's README (no wiki), not the author's
[rm-xovi-extensions](https://github.com/asivery/rm-xovi-extensions).
AppLoad's README does describe starting an app from QML,
`AppLoadLauncher.launchApplication(id, args, env, isWindowed)`, and the
manifest's fields (`name`, `application`, `workingDirectory`,
`environment`, `args`, `qtfb`, `disablesWindowedMode`, `aspectRatio`).  The
author says not to make xovi start at boot, so the triple press after a
restart stays whatever is done here.

**The plan.**  AppLoad puts its own sidebar entry there with a QMLDiff
patch (`.qmd`) read by **qt-resource-rebuilder** (already on the tablet)
from `/home/root/xovi/exthome/qt-resource-rebuilder/` when xovi starts.  A
`.qmd` of our own can do the same for one app: a "Newton" item in that
sidebar, with the Newton icon, whose tap calls
`AppLoadLauncher.launchApplication("newton-test", ...)` - the screen, pen
and keyboard then work exactly as from the launcher.  It would live in
`tools/remarkable/` (documented, installed by `package.py` beside the app);
removing the file removes the icon, nothing of reMarkable's is changed on
disk, and it applies only while xovi is loaded.

**The catch.**  `.qmd` files are tied to the firmware: they are hashed
against a version-specific hash table (`$XOVI_EXTHOME/rebuild_hashtable`
after installing or updating qt-resource-rebuilder or the OS), and
xochitl's QML changes between releases, so a patch may need redoing after
an update (it then simply does not apply).  Model ours on AppLoad's own
sidebar patch for the same firmware, and write the firmware version it was
made for into the file.

**Steps, when the tablet is connected** (read-only first; ask before
installing - installing restarts xochitl, as the triple press does, so
close any open notebook):
1. Read the firmware version, the contents of
   `/home/root/xovi/exthome/qt-resource-rebuilder/` (AppLoad's own `.qmd`
   in particular) and the parts of xochitl's QML the sidebar is made of.
2. Write the `.qmd` (QMLDiff: [asivery/qmldiff](https://github.com/asivery/qmldiff))
   in `tools/remarkable/`, and let `package.py` install it.
3. Install, restart xochitl, check the icon and that a tap starts
   `newton-test`; record the firmware it was checked on here.

Sources: [rm-appload](https://github.com/asivery/rm-appload),
[rm-xovi-extensions](https://github.com/asivery/rm-xovi-extensions)
(qt-resource-rebuilder's README),
[Installing AppLoad](https://xovi.bearblog.dev/appload),
[rm-appload issue #40](https://github.com/asivery/rm-appload/issues/40).

## Palm rejection (2026-12-04)

On the Paper Pro Move the hand resting on the glass while writing moved the
caret: a palm landing between words was taken for a tap with a finger, and
the next words recognised were typed there, halfway down the note.  The
old rule only knew the Marker's contacts - a touch counted once the Marker
had been off the glass for 800 ms, which a pause between words is.

Three minutes of the raw devices, captured while writing with the hand
resting, the Marker held above the glass, the palm put down before the pen,
and one-finger taps (`tools/host/rmtouch.py`, which also judges the rules
on a capture):

- The Marker ("Elan marker input") holds `BTN_TOOL_PEN` while it hovers in
  range, and between words and lines it hovers: every palm contact but one
  began with it in range.
- The touch screen ("Elan touch input", multitouch protocol B) gives each
  contact's `ABS_MT_TOUCH_MAJOR` and now and then `ABS_MT_TOOL_TYPE` 2
  (`MT_TOOL_PALM`).  Palms reported 16 to 33 - often 16 first, then 21 or
  more tens of milliseconds later; finger taps 12 and 8 (one reached 16).
- Two of the session's palm contacts were matched to the pen log's strokes
  by time and length: each was taken as a tap in the middle of the note.

`src/host/remarkable/PalmGuard.h` (ctest `host.PalmGuard`) now refuses a
touch while the Marker is in range and for the hold-off after it leaves,
and while a contact of major 21 or more (`NEWTON_RM_PALM_MAJOR`), or one
the device calls a palm, is on the glass and for the hold-off after it
lifts.  `QTFBPanel` reads the Marker's range where it reads the Marker
directly (the Host page's "Read the Marker directly"; AppLoad's own pen
events carry no hover), and the touch device beside AppLoad's touches,
not grabbed (`NEWTON_RM_PALM=off` leaves it closed).  On the capture: the
old rule took 8 palm contacts for the pen, the new one none, and all 14
finger taps.  With `NEWTON_RM_TRACE` each refused touch is logged
("[rm] touch refused: ...", "[rm] touch not the pen: ...") and the minute's
report counts them.

Tried on the Move the same day: palms no longer moved the caret, but
after the first sentence no finger was the pen again - 4 touches were,
then 296 were refused by the window's own rule.  It had been so before the
change too (the morning's fourteen finger taps never reached the Newton):
the window counts AppLoad's touch presses and releases and lets a finger
be the pen only when the count is one, and AppLoad does not always send a
release (seemingly not for a contact cancelled while the Marker writes),
so the count stayed above zero.  The count is now put right from the
touch device's own contacts (`PalmGuard::Contacts`, logged as "[rm]
touches: N counted, M on the glass").  Tried again: taps moved the caret
before and after a written sentence; the log shows the count corrected 15
times in 114 s (3 counted where 2 or 1 were on the glass, 1 where none
was), 12 touches the pen, 2 refused for the Marker's range or a palm and 34
by the window's own rule (the Marker just up, a second finger).

## Drawing speed on the tablet (2026-10-03)

The drawing work of branch `perf/drawing` (`docs/qd/README.md`, "Drawing
speed") measured on the Paper Pro: two Release cross builds, main's
(2de328ef, from a worktree) and the branch's, run headless over SSH from
`/home/root/newton-perf` (no display touched; `--objects` with the same
object file).  Processor time of the newt task:

| | main | branch |
|---|---|---|
| `redrawbench.ns`, 320x480, a Notepad redraw | 6.8 ms | 1.9 ms |
| the same, Extras / Dates | 7.4 / 9.8 ms | 2.9 / 2.5 ms |
| **810x1080 (the app's size), a Notepad redraw** | **33.3 ms** | **4.8 ms** |
| the same, Extras / Dates | 33.6 / 54.8 ms | 6.0 / 6.0 ms |
| `drawbench.ns`, wall time (opening and closing applications) | 1925 ticks | 1654 ticks |
| `scriptbench.ns`, the ROM's scripts / in all | 3.6 / 18.1 s | 1.4 / 12.4 s |

The 810x1080 runs used a copy of the app's own store (already set up at
that size, so no Setup walk: `redrawbench.ns`'s loop after waiting for
the Notepad).  A redraw on main took two to three of the panel's 33 ms
frames; on the branch it fits in a sixth of one.  The profile of a redraw
on the tablet (`tools/remarkable/README.md`, "Profiling on the tablet")
has the desktop's shape: the Cortex-A53 is about twenty times slower at
everything, the display driver's conversion to grays a larger share
(18% against 11%).  Not measured: the window thread's own work (the
changed rectangle found by comparing the whole display, then painted at
the scale a pixel at a time, `PaintRect`) - it runs on a core of its own
and adds to the latency of what reaches the glass, not to the Newton's
time.

The branch's Release build was put in AppLoad's Newton app (the binary
alone; the one it replaced kept as
`/home/root/newton-perf/newton-installed-backup`).  The "Newton (before)"
and "rmprobe" apps were removed from AppLoad at the owner's asking
(`build_probe.py` remakes rmprobe; `newton-data/newton-before`, the old
app's store, is left).

## Only what changed (2026-10-03)

The window keeps a copy of the grays it last sent (`shown`) and, at each
frame (33 ms, 8 with the pen down), sends what differs.  It used to send
everything that differed as one bounding rectangle, so two small changes
far apart - the status bar and the button bar, the clock and a checkbox -
went to the panel as nearly the whole screen, which the e-ink controller
then refreshed whole.  `src/host/remarkable/ChangedRects.h`
(`FindChangedRects`, ctest `host.ChangedRects`) finds them as up to eight
rectangles instead:

- the display is looked at in bands of 16 rows; a row the same as before
  costs one `memcmp`, a changed one is compared in blocks of 64 pixels and
  each changed block's changed pixels bounded exactly (the Newton may be
  drawing there meanwhile: a block back as it was is passed over);
- a band's runs of changed blocks are its rectangles; rectangles that
  overlap, or whose union wastes fewer than 2048 display pixels (an
  update has a cost of its own), are merged, then the pairs wasting least
  until eight are left; a display wider than 4096 pixels, or more than 64
  rectangles in a frame, falls back to the bounding rectangle;
- each rectangle is copied into `shown` and painted from it, so the panel
  shows exactly what `shown` says even while the Newton draws meanwhile.

The trace (`NEWTON_RM_TRACE=1`, as the app's `run.sh` sets) reports with
the other counts `changes in N frames as M rectangles, P display pixels
sent where one rectangle a frame would have sent Q (R%)`.  Under the qtfb
stand-in (qemu, WSL; `qtfbserver.py` now reports the pixels the updates
named), booting to Welcome at 320x480: main sent a whole-screen update
where this sends the status bar, the button bar and four lines of text -
3.5 M framebuffer pixels for the boot against 5.6 M.

**In use** (the owner's first session with it, 138 s, 810x1080 at 2x):
623 frames of changes went as 1065 rectangles, 9.0 M display pixels where
one rectangle a frame would have sent 15.5 M - 58%.  Of the updates, 867
were under 1% of the screen and 190 between 1 and 10% (55% of the area
sent); three were half the screen or more (two whole-screen, opening an
application).  The pen's latency to the panel did not move with it (a
stroke's median 37 ms against 48 ms in the sessions before; the slowest
about the same): that is the inker's own pace, not the drawing.

Not changed: the
Newton side still blits one dirty rectangle into the gray buffer (that is
the ROM's `UpdateHardwareScreen`, and only processor time); what reaches
the glass is decided here.

## The ghosts cleaned up (2026-12-17)

On the owner's Paper Pro Move the ink in the pen's waveform (Prefs, Screen,
Ink: Pen) was much better to write with, and the ghosting awful: AppLoad's
waveform is the whole window's, so all the Newton draws is drawn in it.
`src/host/remarkable/GhostCleaner.h` (ctest `host.GhostCleaner`) has the
window clear them by a full refresh, qtfb's own - one flash, the waveform
left as it is, so the next stroke is as quick - once nobody is drawing:

- the screen still and the pen up for the time chosen: **Pen ink: clean
  up** on Prefs' Screen page (`penCleanAfter`: 2, 5 - the default -, 10 or
  30 seconds, or never; `NEWTON_RM_CLEAN_AFTER`, in ms, where newton
  starts);
- one second instead, when a quarter of the screen has changed since the pen
  was last down: an application opened, the keyboard put away, a page
  turned.

A flash is for at least 1% of the screen changed, counted by place in a 32
by 32 grid, so the clock's minute never causes one; and a small change does
not put one off.  A pen going down or up does.  Only with the pen's
waveform: Fast and Gray are as they were.  The trace's line counts them
("full refreshes N (n at a pause)").  Not known until it is tried there:
how well one full refresh clears the pen waveform's ghosts, and whether the
flashes are a nuisance.  (Tried the same day: it clears them, but until it
does the ghosts are a nuisance - hence the next.)

### The pen's waveform for the pen alone

Two more choices of Ink, **Pen, then Fast** and **Pen, then Gray**: the
pen's waveform from the moment a stroke has moved two display pixels until
the pen has been up `NEWTON_RM_PEN_REST` ms (700), then the other, with the
area that went out in the pen's sent once more in it.  A tap is not a
stroke, so what it opens is drawn in the cleaner waveform.

`NEWTON_RM_WAVEFORM=switch` did something like it and was slow, and
rm-appload's source says why: the thread AppLoad gives a connection sleeps
a whole second after a refresh mode or a full refresh asked for on it
(`safetyWaitForEventLoopToCatchUp`), and every update sent behind it waits.
But a framebuffer may have several connections, a thread to each, so
`QTFBPanel` opens six more and sends those two messages over one that is
idle (`SendSlow`); with none idle the mode is left for the next update, so
two are never taken out of order.  `qtfbserver.py` sleeps as AppLoad does,
and prints each change of waveform with its time: the pen's is in use with
the stroke's first ink.

### Below AppLoad

Should that not do: reMarkable's own guide
(<https://developer.remarkable.com/documentation/qt_epaper>) runs a Qt Quick
program in xochitl's place (`systemctl stop xochitl`, then
`QT_QUICK_BACKEND=epaper ... -platform epaper`).  The Move's
`libqsgepaper.so` (system 3.29.1) exports
`EPFramebuffer::swapBuffers(QRect, EPScreenMode, flags)` and
`EPScreenModeMap::setModeForRegion` - a waveform to an area, where AppLoad
has one for the window ([asivery/epfb-re](https://github.com/asivery/epfb-re),
GPL-3, and [chiappa](https://github.com/gitman-101111/chiappa), MIT, use
them).

The trial of it, `tools/remarkable/epdtest.c` (run by `epdtest.py`, which
says how xochitl is stopped and always brought back): a page of strips to
write in, each with its waveforms.  What the owner saw (a Move, system
3.29.1, 2026-12-17):

- ink in the pen's waveform with no flags (the library's "pen (ui)", which
  by the look of it is what AppLoad's `ufast` gives) was the best; with
  flag 2 (the library's own "pen") it was not to be seen at all; in mono
  it was slower and less clear;
- with that ink, taken off or replaced by text 1.5 s after the pen lifted,
  **no ghosts** in any of four ways: the UI waveform, the quality one
  (content), mono, or quality and the library's soft ghost removal
  (`ghostControl(2)`);
- a menu opened and closed in the UI or the quality waveform: both very
  quick, the quality one perhaps a little cleaner.

## The panel without AppLoad (2026-12-17)

`src/host/remarkable/EpaperPanel.cpp` is a second panel beside
`QTFBPanel.cpp`, chosen with `NEWTON_RM_PANEL_DRIVER=epaper`: newton loads
the tablet's own `libqsgepaper.so` (and Qt's Core and Gui, which it needs)
and gives each update its waveform.  The ink goes out in the pen's;
everything else in the quality one; what was written goes out in the quality
one again once the pen has rested ("Writing only adds", below).  The Host panel's ink settings are left off: there is nothing to
choose.  (For the windows there is: below.)  On the owner's Move
(2026-12-17): the pen good, finger taps right, the power button and Shutdown
Newton both back to xochitl; but ghosts after rubbing out and after the
Extras drawer, and applications opening slowly, in two steps.

**Drawn once.**  The two steps were the Newton's zoom: `demo/redraws.ns` with
`epaperstub.c` on the Move shows a view opening or closing as three or four
pictures, each over the last, within 100 to 150 ms, and each was sent - to a
glass still turning to the one before.  Now a change that is not ink is held
until the display has been still 40 ms (`NEWTON_RM_QUIET`; at most 250 ms,
`NEWTON_RM_HELD`) and, when it is a fifth of the screen or more, goes out as one
rectangle: one update for each opening or closing.  The zoom
itself is left out ("Animations" on the Screen page of Prefs turns it on;
`gHostNoViewEffects`, as the Newton's own noFX preference
does it), being 100 to 150 ms nobody sees; and so is a button's turning black
under a quick tap ("Buttons darken on a quick tap"; `NEWTON_RM_TAP`, 250 ms), which the window it opens, over
the same part of the glass, would have to wait for.  The page's "Windows" (`NEWTON_RM_WINDOWS`) says how what is not ink is drawn:
0 ("Clean") in the quality waveform; 1 in the quality one, a large change as a
full refresh; 2 ("Fast") in the animation's, all but the writing and its
tidying.  Never twice: mono at once and then the quality one after 0.6 s was
tried (2026-12-17) and taken out - the owner saw a window's border, a
checkerboard of black and white dots, go from black to gray, and the Extras
Drawer change twice.  Rectangles are joined only where no unchanged gray lies
between them (`JoinChangedRects`): the button bar is gray, and was sent again
with a window whose button had changed.

**Grays in the animation's waveform.**  With every window sent once the Extras
Drawer still flickered, and Dates, Names and the In/Out Box did not: its icons
are gray.  `epdtest.py run --drawer` opens the drawer, the Newton's own picture,
in four ways, and the owner judged (2026-12-17): quality and UI stutter;
animation is fast with no ghosts to speak of; quality with the grays as black
and white dots is fast, at times a little late.  So an ordinary change that
brings grays or takes them away goes out in mode 2 (`kRefreshGray`), the rest
in the quality one as before.

The owner's verdict on the Move (2026-12-17): no stutter left in the drawer or
the button bar, "Clean" and "Fast" both quick, a little ghosting with both and
perhaps less with "Clean", which stays the default.

`epdtest.py run --bench` (2026-12-17) timed the panel's power after a swap: on
within 25 to 50 ms in every waveform, after 45 s of stillness too, and off
about 3.5 s later whatever the waveform (4.1 s for a window opening in the
quality one) - so waking costs nothing to speak of, and the power says nothing
of which waveform is the quickest.

**Sleep.**  The tablet suspends by itself whenever nobody holds a wake lock
(`/sys/power/autosleep` is "mem"; read on the Move, 3.29.1, 2026-12-17).  On its
charger udev holds one (`43-charger.rules`), off it xochitl must - and xochitl is
stopped here.  So `run.sh` takes one, "newton", before it stops xochitl, newton
keeps it (`remarkable/Slumber.cpp`) and the unit's `ExecStopPost` lets it go once
xochitl is back.  newton lets go of it itself only while the Newton is off: the
Newton's own sleep (Prefs' sleep time, or the power button pressed shortly) locks
the screen and leaves the lock screen on the glass, as on the T-Deck Pro
(`docs/host-lock-screen.md`, "Sleep"), and 5 s later, the panel's power gone, the
tablet may suspend.  A finger, the Marker or the button wakes it; so does the
Newton's next alarm, through a timer that resumes the tablet
(`CLOCK_BOOTTIME_ALARM`).  `EPOLLWAKEUP` on the input devices keeps it from going
back to sleep over an event newton has not read.  A touch that only
resumed the tablet, over before the glass could tell of it, is told by the
interrupt (`/sys/power/pm_wakeup_irq`), and the lock is held 3 s for the next:
on the Move (2026-12-17) the first touch after seven minutes' suspend was lost
and the tablet asleep again a second later.  The slide that wakes it unlocks it
too (`HostKeyboardKeepWakingStroke`), and the lock screen says "Asleep Zzzzz..." in the
clock's place until it is awake, for no clock runs (`HostLockShowsAsleep`).
`powerlog.py` writes down what it all costs: in use newton took 5.5% of a core
on average, 22% at most over ten seconds' writing, idle under 1%, asleep none.  The power button held two
seconds closes newton.  `epaperstub.py --sleep` runs this on another host, with
files for the wake lock; the suspend itself only the tablet has.

**Writing only adds.**  Rubbing out and writing still ghosted, where the trial's
strips had not: there the ink lay still for 1.5 s and went in one update.  The
Newton draws its own ink over the window's line 50 ms behind, which took away
the line's edges in the pen's waveform, and it takes recognised words away
while the next is being written.  Now, from a stroke's beginning until the pen
has rested ("Writing tidied" on the Screen page, `NEWTON_RM_INK_REST`, 500 ms; 1500 until 2026-12-20),
the glass is only added to (`PaintInk`); what the Newton takes away is held,
and all of it goes out at the end in one update in the quality waveform.  A
window opened over the writing, or something dragged by the pen, does not wait;
a change away from the writing is sent as ever.  Something counts as dragged
only when what goes lighter lies within 16 pixels of where the stroke has been
(a slider's knob): the word before, recognised and its ink taken away inside the
same rectangle as the stroke, once counted too, and the next word's ink then
waited for the glass as a drag would.  `epaperstub.py` holds the glass
against the Newton's display at the end of its run.

- The library is used by its C++ names through `dlsym`, with no Qt headers.
  Its picture is a `QImage` inside the `EPFramebuffer` object, at 0x98 (found
  in the disassembly of `setBuffers`): an offset of system 3.29.1's library,
  checked at start - the panel is refused if the image there is not the
  panel's size, and xochitl comes back.
- xochitl must not run: the library takes `/tmp/epframebuffer.lock`.
  `package.py --direct` makes an application that starts either way: AppLoad's
  when "Fast screen" on the Screen page of Prefs is off (from the next
  start; `directScreen=0` beside the store), else its `run.sh` has systemd run
  newton as a unit of its own, `newton-direct`; that stops xochitl (AppLoad
  with it), and its `ExecStopPost` starts xochitl again however newton ended.
- Should the panel refuse (another system's library), newton exits rather than
  run with nothing on the glass, xochitl comes back, and "Fast screen" is off
  the next time.
- With no AppLoad the fingers and the power button are read from their
  devices.  **The power button closes newton** (as AppLoad's drag down from
  the top does); it does not put the tablet to sleep, and nothing else does
  either while newton runs.
- NOT YET: turning with the tablet (portrait only), sleep, the tablet's
  battery warning and its frontlight, AppLoad's on-screen keyboard (the
  Newton's own is there, and the type folio).
- `tools/remarkable/epaperstub.py` runs it on another host, with a stand-in
  for the library and the input devices: a tap, a stroke and the power button.
  It passes when newton ends by itself, the glass is the Newton's display at
  the end, and the pen's line put the Newton's ink there first (the ink not
  sent again: "a line, a gap, a line", 2026-12-20).  ctest
  `host.RemarkableEpaperStub` runs it in a build made with
  `-DNEWTON_HOST_WINDOW=remarkable` for the computer itself (`build/rmhost`:
  configured with the system's clang, `-DCMAKE_CXX_FLAGS="-isystem ..."` for
  OpenSSL's headers where they are not installed).

## Battery life (2026-11-02)

What newton costs the tablet at rest, measured with
`tools/remarkable/rmthreads.sh` (each thread's CPU time and context
switches over 20 s, newton left alone at Setup's first screen); the
T-Deck Pro's battery work (docs/host-tdeck-pro.md, "Battery life") is
where most of the causes were found.

| build, how run | CPU in 20 s | switches/s | the busiest thread |
|---|---|---|---|
| 2026-10-14, headless over SSH | 4.12 s (20% of a core) | 745 | the Newton's: idling every 6.5 ms for nothing |
| 2026-11-02, headless over SSH | 0.03 s | ~30 | - |
| 2026-11-02, from AppLoad | 3.95 s (20% of a core) | ~324 | the window's: 3.66 s |
| 2026-11-02, the window waiting, from AppLoad | 0.25 s (1%) | ~299 | the Newton's idle task: 190 a second |
| 2026-11-02, the keyboard task waiting, from AppLoad | 0.04 s | ~14 | the window's: 6.5 a second |

- **The Newton's idle spin** (`TNotebook::Idle`, fixed 2026-11-01 as the
  ROM has it; `docs/work-log.md`) was in every build before that: the
  tablet's had it until the build of 2026-11-02 was put in its AppLoad
  directory (the one before kept beside it as `newton.2026-10-14`).
- **The window looked for changes thirty times a second**
  (`src/host/remarkable/HostWindow.cpp`: `FindChangedRects` over the whole
  810x1080 display every 33 ms, whether anything was drawn or not) - 18% of
  a core with nothing changing.  Now it waits: newton hands the screen
  driver's `gHostScreenChanged` (`hal/host/HostScreen.h`) to the window's
  `HostWindowScreenChanged` (`host/HostWindow.h`), which marks the display
  changed and, the first time since the window last looked, writes a byte
  to a pipe the panel's `poll` waits on beside the pen and AppLoad's socket
  (`Panel.h`'s `SetWakeFd`); a setting, a signal or the stop wakes it too.
  The display is looked at only once the Newton has drawn - with the pen
  up at most once a frame, as before - and with nothing to do the window
  waits up to 5 s (1 s while there is no folio to look for).  The window's
  thread is now 6.5 wakes a second and no measurable time; the pen and the
  drawing felt the same.  Every desktop window still refreshes on a 30 Hz
  timer (X11 comparing the screen, Windows and macOS redrawing it; their
  `HostWindowScreenChanged` does nothing), and the Android host's looks
  every 4 ms.
- **The Newton woke 100-190 times a second** under AppLoad (its idle task
  sleeping to the next timer, `HostSleepUntil`: a thread in
  `hrtimer_nanosleep` 190 times a second and the task it woke 95), 20 times
  headless: the host's keyboard task looked for keys every 10 ms.  Since
  2026-11-02 it waits for them (docs/host-runtime.md, "The idle task's
  wait"): 0.04 s of CPU in 20 s under AppLoad, ~14 switches a second in
  all.
- **Sleep**: the panel keeps its picture for nothing, so the T-Deck Pro's
  arrangement fits (docs/host-lock-screen.md, "Sleep":
  `gHostScreenKeepsPicture`, the machine asleep while locked); today the
  Newton's sleep blanks the reMarkable's display to white and its wait
  looks every 10 ms (`hal/host/Power.cpp`, no `gHostSleepWait`).

## Risks

- **Live ink latency.**  xochitl's own ink is drawn by its compositor with
  prediction; a qtfb client's ink goes newton -> message -> AppLoad -> Qt
  scene graph -> waveform.  The fast mode is AppLoad's best; the probe's
  `--qtfb` mode is there to measure it.  If it is too slow the next step is
  the Newton's live inker drawing into the framebuffer directly and sending
  just its stroke's rectangle (it already blits only a tile), or asking
  AppLoad for *ufast*.
- **Ghosting** on the gray waveform; the settle and full-refresh policy is
  tunable from the environment while it is being tuned.
- **xovi/AppLoad are community software** layered on xochitl by
  `LD_PRELOAD`; a reMarkable software update can break them until they catch
  up (the tablet is on 3.25.1.1; AppLoad's latest commit adds "support for
  3.29").  newton itself depends only on the qtfb protocol.  Without xovi a
  program could own the panel only by stopping xochitl and driving DRM with
  a waveform engine of its own - not attempted.
- **rmkit** has no Paper Pro support, needs the 64-bit patch, and its signal
  handlers conflict with newton's; it stays the secondary path.
- **Power**: what sleeping the tablet does to a running AppLoad app is
  unknown; newton's own sleep (F12) is mapped but probably unreachable.
- **Licences**: AppLoad, the shim and the qtfb clients are GPL-3 - nothing of
  them is in this repository or linked into newton (the shim is the user's
  own, preloaded at run time by the rmkit variant's manifest).  rmkit is MIT,
  fetched rather than committed; a newton-rmkit given to others carries its
  notice.

## Staged plan

1. *(done on the branch)* cross build, PIE fix, qtfb window, rmkit panel,
   probe, stand-in server, packaging; headless boot on the tablet.
2. *(the owner, half an hour)* "On the device" steps 1-5: the glass, the pen,
   the folio.  Small fixes from what they show - orientation, the power key,
   coordinates - a day.
3. Tune the refresh: measure ink latency with the probe and with newton;
   if needed have the live inker's tile updates go out at once in the fast
   waveform (the window already knows the inker's rectangle is all that
   changed) - one to three days.
4. *(the folio at start-up done; turning as the tablet turns needs a newer AppLoad: "Rotation" above)* Rotation (AppLoad's DEVICE_STATE_CHANGED -> the Newton's
   `SetScreenOrientation`, the panel image turned), the Move's size, touch
   gestures (two fingers for scrolling?) - two days.
5. Distribution: a `Newton` package for Vellum (apk) or AppLoad's own format,
   with the object file and a first-run store; stripping the binary (37 MB
   with debug info) - a day.
6. Optional: a startup check (or a different test) so that no host build can
   take its own natives for ROM addresses again (`kROMCodeLimit`), merged to
   main independently of the port.
