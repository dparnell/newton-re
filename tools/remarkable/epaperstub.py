#!/usr/bin/env python3
"""Run newton's reMarkable build on this computer with epaperstub.c for the
Move's screen library and input devices (docs/host-remarkable.md, "The panel
without AppLoad"):

    python3 tools/remarkable/epaperstub.py --newton build/rmhost/host/newton --cc cc -o build/epaperstub -- <newton's arguments>

It boots newton, taps with a finger, writes a stroke with the Marker, presses
the power button, and leaves OUT/log (newton's and the stand-in's lines) and
OUT/glass.pgm (the picture at the end).  Exit status 0 if newton ended by
itself, having sent ink in the pen's waveform (mode 0) and the rest in the
quality one (mode 4), the glass at the end is the Newton's display, and the
pen's line had put the Newton's ink on the glass already at least once (the
line drawn as the live ink is: an update of the ink over it is what left
"a line, a gap, a line" on the Move until 2026-12-20).  ctest
host.RemarkableEpaperStub, in a build with -DNEWTON_HOST_WINDOW=remarkable
made for this computer.
"""
import argparse
import os
import re
import signal
import struct
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
W, H = 954, 1696
EV_SYN, EV_KEY, EV_ABS = 0, 1, 3


class Device:
    def __init__(self, path):
        if os.path.exists(path):
            os.remove(path)
        os.mkfifo(path)
        self.fd = os.open(path, os.O_RDWR | os.O_NONBLOCK)

    def send(self, *events):
        now = time.time()
        data = b"".join(struct.pack("llHHi", int(now), int(now % 1 * 1e6), *e) for e in events + ((EV_SYN, 0, 0),))
        os.write(self.fd, data)


def pgm(path):
    with open(path, "rb") as f:
        data = f.read()
    kind, w, h, _ = data.split(None, 4)[:4]
    return int(w), int(h), data[len(data) - int(w) * int(h):]


def compare(out):
    """How many of the Newton's pixels the glass shows otherwise (565's rounding allowed for)."""
    shots = sorted((f for f in os.listdir(out) if re.match(r"panel-\d+\.pgm$", f)), key=lambda f: os.path.getmtime(os.path.join(out, f)))
    if not shots:
        return "no snapshot: all"
    w, h, display = pgm(os.path.join(out, shots[-1]))
    gw, gh, glass = pgm(os.path.join(out, "glass.pgm"))
    scale = min(gw // w, gh // h)
    left, top = (gw - w * scale) // 2, (gh - h * scale) // 2
    return sum(abs(display[y * w + x] - glass[(top + y * scale + scale // 2) * gw + left + x * scale + scale // 2]) > 8
               for y in range(h) for x in range(w))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--newton", required=True)
    parser.add_argument("--cc", default="cc", help="the C compiler (in one word, or e.g. 'zig cc')")
    parser.add_argument("-o", "--out", default="build/epaperstub")
    parser.add_argument("--boot", type=float, default=12, help="seconds to wait for the Newton to be up")
    parser.add_argument("--tap", default="477,848", help="where the finger taps, in panel pixels")
    parser.add_argument("--sleep", action="store_true", help="the Newton switched off by the power button, woken and unlocked by one slide of a finger, then off and woken by the button")
    parser.add_argument("rest", nargs="*")
    args = parser.parse_args()
    out = os.path.abspath(args.out)
    os.makedirs(out, exist_ok=True)
    stub = os.path.join(out, "epaperstub.so")
    subprocess.run(args.cc.split() + ["-shared", "-fPIC", "-w", "-o", stub, os.path.join(HERE, "epaperstub.c"), "-ldl"], check=True)
    power, pen, glass = (Device(os.path.join(out, "event%d" % i)) for i in (0, 2, 3))
    for name in ("wake_lock", "wake_unlock"):               # (the tablet's /sys/power: what newton writes there is kept)
        open(os.path.join(out, name), "w").close()
    env = dict(os.environ, NEWTON_RM_WAKE_DIR=out, NEWTON_EPAPER_LIBRARY=stub, LD_PRELOAD=stub, EPAPERSTUB_INPUT=out, NEWTON_RM_PANEL_DRIVER="epaper",
               NEWTON_RM_PANEL="%dx%d" % (W, H), EPAPERSTUB_OUT=os.path.join(out, "glass.pgm"), NEWTON_RM_TRACE="1",
               NEWTON_RM_SNAPDIR=out, NEWTON_RM_PENLOG=os.path.join(out, "pen.log"))
    with open(os.path.join(out, "log"), "w") as log:
        newton = subprocess.Popen([args.newton] + args.rest, stdout=log, stderr=log, env=env)
        time.sleep(args.boot)
        x, y = (int(v) for v in args.tap.split(","))
        glass.send((EV_ABS, 0x2f, 0), (EV_ABS, 0x39, 7), (EV_ABS, 0x35, x * 1248 // W), (EV_ABS, 0x36, y * 2208 // H), (EV_ABS, 0x30, 8))
        time.sleep(0.1)
        glass.send((EV_ABS, 0x39, -1))
        time.sleep(2)
        pen.send((EV_KEY, 0x140, 1))
        for i in range(60):
            px, py = 200 + i * 8, 500 + (i % 20) * 6
            pen.send((EV_ABS, 0, px * 6760 // W), (EV_ABS, 1, py * 11960 // H), (EV_KEY, 0x14a, 1))
            time.sleep(0.01)
        pen.send((EV_KEY, 0x14a, 0))
        pen.send((EV_KEY, 0x140, 0))
        time.sleep(0.5)
        for i in range(60):                                 # a second stroke soon after, over the first one's end
            px, py = 600 + i * 4, 500 + (i % 20) * 6
            pen.send((EV_ABS, 0, px * 6760 // W), (EV_ABS, 1, py * 11960 // H), (EV_KEY, 0x14a, 1))
            time.sleep(0.01)
        pen.send((EV_KEY, 0x14a, 0))
        time.sleep(5)
        newton.send_signal(signal.SIGUSR2)                  # the Newton's own display, to hold the glass against
        time.sleep(1)

        def press(seconds=0.1):
            power.send((EV_KEY, 116, 1))
            time.sleep(seconds)
            power.send((EV_KEY, 116, 0))

        def locks():
            return tuple(len(open(os.path.join(out, name)).read().split()) for name in ("wake_lock", "wake_unlock"))
        slept = []
        if args.sleep:
            for how in ("finger", "button"):
                before = locks()
                press()
                time.sleep(9)                               # (the lock screen drawn, and the lock let go 5 s later)
                asleep = locks()
                if how == "finger":
                    newton.send_signal(signal.SIGUSR2)      # (the lock screen, asleep)
                    time.sleep(0.5)
                    for i in range(50):                     # one slide, which wakes it and unlocks it
                        x = 100 + i * 17
                        glass.send((EV_ABS, 0x2f, 0), *(((EV_ABS, 0x39, 8),) if i == 0 else ()),
                                   (EV_ABS, 0x35, x * 1248 // W), (EV_ABS, 0x36, 1536 * 2208 // H), (EV_ABS, 0x30, 8))
                        time.sleep(0.02)
                    time.sleep(0.2)
                    glass.send((EV_ABS, 0x39, -1))
                else:
                    press()
                time.sleep(1.5)
                slept.append((how, before, asleep, locks()))
        press(2.6)                                          # held: newton closes
        try:
            status = newton.wait(30)
        except subprocess.TimeoutExpired:
            newton.kill()
            status = "killed: it did not end"
    text = open(os.path.join(out, "log"), errors="replace").read()
    modes = re.findall(r"^epaperstub: .* mode (\d) flags (\d)$", text, re.M)
    differ = compare(out)
    strokes = open(os.path.join(out, "pen.log")).read().split("\n")
    print("newton ended: %s; updates: %d in the pen's waveform, %d in the quality one, %d full; %d pen events; shut down: %s"
          % (status, modes.count(("0", "0")), modes.count(("4", "0")), modes.count(("4", "1")), len(strokes) - 1, "epaperstub: shut down" in text))
    for how, before, asleep, awake in slept:
        print("switched off: the wake lock %s; then by the %s: %s" % ("let go" if asleep[1] == before[1] + 1 else "STILL HELD",
              how, "taken again" if awake[0] == before[0] + 1 else "NOT TAKEN"))
    if args.sleep:
        slide = text[text.rindex("the tablet awake", 0, text.index("the screen unlocked")):text.index("the screen unlocked")] if "the screen unlocked" in text else ""
        lines = len(re.findall(r"^epaperstub: .* mode 0 flags 0$", slide, re.M))
        moves = len(re.findall(r"^epaperstub: .* mode [24] flags 0$", slide, re.M))
        print("pen's lines drawn by that slide: %d; the slider seen to move: %d times" % (lines, moves))
        print("the slide that woke it %s" % ("unlocked it" if "the screen unlocked" in text else "DID NOT UNLOCK IT"))
    sleeps = (not args.sleep or ("the screen unlocked" in text and lines < 5 and moves > 5)) and all(b[1] + 1 == s[1] and b[0] + 1 == a[0] for _, b, s, a in slept) and locks()[0] > 0
    print("the glass at the end and the Newton's display: %s" % ("the same" if differ == 0 else "%s pixels differ" % differ))
    reports = re.findall(r"ink already on the glass (\d+)", text)
    onGlass = int(reports[-1]) if reports else 0
    print("the Newton's ink already on the glass: %d times" % onGlass)
    return 0 if status == 0 and sleeps and (differ == 0 or args.sleep) and modes.count(("0", "0")) > 10 and ("4", "0") in modes and "epaperstub: shut down" in text and (onGlass > 0 or args.sleep) else 1


if __name__ == "__main__":
    sys.exit(main())
