#!/usr/bin/env python3
"""The Rosetta call record and its two players, end to end.

Usage:
    python test_rosettacalls.py <test_Reading> <rosettacalls> [<build_dir>]

1. Runs test_Reading (the engine reading words drawn by a program - no
   one's own handwriting) with NEWTON_ROSETTA_CALLS set, so the engine's
   calls are written down (src/recognition/RosettaCalls.h).
2. Plays the record through the reconstruction again with `rosettacalls`
   and checks that every word comes back as it was first read.
3. When <build_dir> has the ROM's extraction and the `unicorn` package is
   there, plays it through the ROM's own engine with rosettarom.py and
   checks that the ROM reads every word the same, candidates and scores.

Everything runs with NEWTON_ROM_BUGS=1: the engine has ROM bugs the host
fixes by default, and the ROM is compared as it is.  Prints
"test_rosettacalls: all passed" (or says what it skipped).
"""

from __future__ import annotations

import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ANALYSIS = os.path.join(HERE, "..", "analysis")


def compare(a: str, b: str) -> bool:
    r = subprocess.run([sys.executable, os.path.join(ANALYSIS, "rosettacompare.py"), a, b],
                       capture_output=True, text=True)
    print(r.stdout.strip())
    return r.returncode == 0


def main() -> int:
    if len(sys.argv) < 3:
        print(__doc__)
        return 2
    reading, player = sys.argv[1], sys.argv[2]
    build = sys.argv[3] if len(sys.argv) > 3 else None
    env = dict(os.environ, NEWTON_ROM_BUGS="1")
    with tempfile.TemporaryDirectory() as tmp:
        calls = os.path.join(tmp, "calls.txt")
        subprocess.run([reading], env=dict(env, NEWTON_ROSETTA_CALLS=calls), check=True,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        lines = open(calls, encoding="latin-1").read().splitlines()
        words = sum(1 for l in lines if l.startswith("W "))
        if words == 0 or not any(l.startswith("C ") for l in lines):
            print("test_rosettacalls: FAIL: the record has no strokes or no words")
            return 1

        host = os.path.join(tmp, "host.txt")
        subprocess.run([player, calls, "-o", host], env=env, check=True)
        if not compare(calls, host):
            print("test_rosettacalls: FAIL: rosettacalls read the record differently")
            return 1

        skipped = ""
        rom_bin = os.path.join(build, "rom.bin") if build else ""
        try:
            import unicorn  # noqa: F401
            have_unicorn = True
        except ImportError:
            have_unicorn = False
        if not (rom_bin and os.path.exists(rom_bin)):
            skipped = " (the ROM side skipped: no ROM extraction)"
        elif not have_unicorn:
            skipped = " (the ROM side skipped: no unicorn package)"
        else:
            rom = os.path.join(tmp, "rom.txt")
            subprocess.run([sys.executable, os.path.join(ANALYSIS, "rosettarom.py"), build, calls, "-o", rom], check=True)
            if not compare(host, rom):
                print("test_rosettacalls: FAIL: the ROM's engine read the record differently")
                return 1
    print("test_rosettacalls: all passed, %d words%s" % (words, skipped))
    return 0


if __name__ == "__main__":
    sys.exit(main())
