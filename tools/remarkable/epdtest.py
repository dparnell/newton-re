#!/usr/bin/env python3
"""Try the Paper Pro Move's panel without xochitl and AppLoad: which waveform
leaves the fewest ghosts (epdtest.c; docs/host-remarkable.md, "Below AppLoad").

    python3 tools/remarkable/epdtest.py build -o build/epdtest --zig <zig>
    python3 tools/remarkable/epdtest.py install -o build/epdtest [--host remarkable]
    python3 tools/remarkable/epdtest.py run [--host remarkable] [--seconds 180] [--bench]
    python3 tools/remarkable/epdtest.py log -o build/epdtest [--host remarkable]

`build` compiles epdtest.c for the tablet and draws its pages (Pillow).
`install` copies them to /tmp/epdtest there: memory, gone at a restart; nothing
on the tablet is changed.  `run` STOPS xochitl (and with it AppLoad and any
application it has open - close newton first), runs the test for at most
--seconds and starts xochitl again.  That is done by systemd on the tablet,
not by this program or the SSH connection: the test is a unit of its own whose
ExecStopPost starts xochitl however the test ended, killed at a time limit
(RuntimeMaxSec), and a second timer starts xochitl 30 s after that in any
case.  --bench times the waveforms by itself, about a minute and a half.
`build --drawer closed.pgm open.pgm` and `run --drawer` open the Newton's own
Extras Drawer in four ways instead (the pictures are epaperstub's, of newton
with the drawer closed and open).  `log` fetches what the test wrote.
"""
import argparse
import os
import subprocess

HERE = os.path.dirname(os.path.abspath(__file__))
W, H = 954, 1696
THERE = "/tmp/epdtest"
STRIPS = [(200, 480, "A"), (490, 770, "B"), (780, 1060, "C"), (1070, 1350, "D")]      # epdtest.c's kStrips
WORDS = ["Newton", "handwriting", "quick fox", "lazy dog"]
MENU = (150, 300, 800, 1200)
BUTTONS = ["Menu 1", "Menu 2", "Clean", "Quit"]


def pages(out):
    from PIL import Image, ImageDraw, ImageFont
    name = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"
    small, big = ImageFont.truetype(name, 30), ImageFont.truetype(name, 90)
    page = Image.new("L", (W, H), 255)
    draw = ImageDraw.Draw(page)
    draw.text((30, 30), "Screen test. Write in strips A to D, then wait.", font=small, fill=0)
    draw.text((30, 75), "Your ink becomes text; write again and it is erased.", font=small, fill=0)
    draw.text((30, 120), "Test 2: the same pen in all. Which strip has the fewest ghosts?", font=small, fill=0)
    for top, bottom, label in STRIPS:
        draw.rectangle((10, top, W - 11, bottom - 1), outline=0, width=3)
        draw.text((25, top + 8), label, font=small, fill=0)
    for i, label in enumerate(BUTTONS):
        left = i * W // 4
        draw.rectangle((left + 10, 1420, left + W // 4 - 10, 1660), outline=0, width=4)
        draw.text((left + W // 8, 1540), label, font=small, fill=0, anchor="mm")

    def save(image, file):
        with open(os.path.join(out, file), "wb") as f:
            f.write(image.tobytes())
    save(page, "page.raw")
    page.save(os.path.join(out, "page.png"))
    for i, (top, bottom, _) in enumerate(STRIPS):
        text = page.copy()
        ImageDraw.Draw(text).text((W // 2, (top + bottom) // 2), WORDS[i], font=big, fill=0, anchor="mm")
        save(text, "text%d.raw" % i)
    menu = Image.new("L", (W, H), 255)
    draw = ImageDraw.Draw(menu)
    left, top, right, bottom = MENU
    draw.rectangle((left, top, right - 1, bottom - 1), outline=0, width=8)
    for i in range(8):
        y = top + 60 + i * 105
        if i % 2:
            draw.rectangle((left + 20, y - 40, right - 21, y + 60), fill=0)
        draw.text((left + 60, y - 10), "Menu item %d" % (i + 1), font=small, fill=255 if i % 2 else 0)
    save(menu, "menu.raw")


def drawer_pages(out, closed, opened):
    """page.raw, menu.raw and text0.raw from two pictures of the Newton's
    screen (epaperstub's, EPAPERSTUB_OUT): the Extras Drawer closed and open."""
    from PIL import Image, ImageDraw, ImageFont
    name = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"
    big, small = ImageFont.truetype(name, 70), ImageFont.truetype(name, 30)
    page, menu = Image.open(closed).convert("L"), Image.open(opened).convert("L")
    assert page.size == (W, H) and menu.size == (W, H)
    draw = ImageDraw.Draw(page)
    draw.rectangle((0, 72, W, 360), fill=255)
    for i, label in enumerate(["A", "B", "C", "D", "Quit"]):
        left = i * W // 5
        draw.rectangle((left + 8, 92, left + W // 5 - 8, 288), outline=0, width=4)
        draw.text((left + W // 10, 190), label, font=big if i < 4 else small, fill=0, anchor="mm")
    draw.text((W // 2, 325), "Tap a letter with the pen: the drawer opens. Tap again: it closes.", font=ImageFont.truetype(name, 26), fill=0, anchor="mm")
    # the grays as dots of the panel's own size, black and white only (an
    # ordered dither)
    bayer = [0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5]
    dots = Image.new("L", (W, H))
    dots.putdata([255 if g > (bayer[(i // W % 4) * 4 + i % W % 4] * 16 + 8) else 0 for i, g in enumerate(menu.getdata())])
    for image, file in [(page, "page.raw"), (menu, "menu.raw"), (dots, "text0.raw")] + [(page, "text%d.raw" % i) for i in (1, 2, 3)]:
        with open(os.path.join(out, file), "wb") as f:
            f.write(image.tobytes())
    page.save(os.path.join(out, "page.png"))
    dots.save(os.path.join(out, "dots.png"))


def ssh(host, command):
    return subprocess.run(["ssh", "-o", "BatchMode=yes", "-o", "ConnectTimeout=8", host, command], check=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("step", choices=["build", "install", "run", "log"])
    parser.add_argument("-o", "--out", default="build/epdtest")
    parser.add_argument("--zig", default="zig")
    parser.add_argument("--host", default="remarkable")
    parser.add_argument("--seconds", type=int, default=180)
    parser.add_argument("--bench", action="store_true", help="time the waveforms, nobody writing")
    parser.add_argument("--drawer", nargs="*", metavar="PGM", help="the Extras Drawer opened four ways (build: the Newton's screen without it and with it)")
    args = parser.parse_args()
    if args.step == "build":
        os.makedirs(args.out, exist_ok=True)
        subprocess.run([args.zig, "cc", "-target", "aarch64-linux-gnu.2.31", "-O2", "-Wall", "-s", "-o",
                        os.path.join(args.out, "epdtest"), os.path.join(HERE, "epdtest.c"), "-ldl"], check=True)
        if args.drawer:
            drawer_pages(args.out, *args.drawer)
        else:
            pages(args.out)
    elif args.step == "install":
        ssh(args.host, "mkdir -p " + THERE)
        files = [os.path.join(args.out, f) for f in ["epdtest", "page.raw", "menu.raw"] + ["text%d.raw" % i for i in range(4)]]
        subprocess.run(["scp", "-q", "-o", "BatchMode=yes"] + files + [args.host + ":" + THERE + "/"], check=True)
        ssh(args.host, "chmod 755 %s/epdtest; ls -la %s" % (THERE, THERE))
    elif args.step == "run":
        back = "systemctl reset-failed xochitl; systemctl start xochitl"
        limit = args.seconds + 20
        ssh(args.host,
            "if pidof newton > /dev/null; then echo 'newton is open: close it first'; exit 1; fi; "
            "systemctl stop epdtest-back.timer 2> /dev/null; systemctl reset-failed epdtest epdtest-back.timer epdtest-back.service 2> /dev/null; "
            "systemd-run --collect --unit=epdtest-back --on-active=%d /bin/sh -c '%s' && "
            "systemd-run --collect --unit=epdtest -p RuntimeMaxSec=%d -p TimeoutStopSec=5 "
            "-p \"ExecStopPost=/bin/sh -c '%s'\" "
            "/bin/sh -c 'systemctl stop xochitl; sleep 1; exec %s/epdtest %s %d%s > %s/log 2>&1'"
            % (limit + 30, back, limit, back, THERE, THERE, args.seconds, " bench" if args.bench else " drawer" if args.drawer is not None else "", THERE))
    else:
        with open(os.path.join(args.out, "log"), "wb") as f:
            subprocess.run(["ssh", "-o", "BatchMode=yes", args.host, "cat %s/log; systemctl is-active xochitl" % THERE], stdout=f, check=True)
        print(open(os.path.join(args.out, "log"), errors="replace").read())


if __name__ == "__main__":
    main()
