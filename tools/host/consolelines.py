#!/usr/bin/env python3
"""Run a program with lines typed at its standard input.

Purpose
    The break loop's ctests (host.NewtonBreakLoop*): newton reads the
    terminal while a break loop runs (src/host/HostConsole.h), and ctest has
    none to give it.

Usage
    python tools/host/consolelines.py [--line TEXT]... [--delay S] [--close] -- program [args...]

    Each --line is written in turn, --delay seconds (0 by default) before
    each.  The input is then kept open until the program ends, as a
    terminal's is; --close ends it instead, as a program started with no
    terminal finds it.

Inputs / outputs
    The program's output is its own (inherited); its exit status is the
    script's.
"""

import argparse
import os
import subprocess
import sys
import time


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--line", action="append", default=[], help="a line to type")
    ap.add_argument("--delay", type=float, default=0, help="seconds to wait before each line")
    ap.add_argument("--close", action="store_true", help="end the input after the lines")
    ap.add_argument("program", nargs="+", help="the program and its arguments, after --")
    args = ap.parse_args()
    if os.path.exists(args.program[0]):         # (Windows finds no relative path with forward slashes)
        args.program[0] = os.path.abspath(args.program[0])
    process = subprocess.Popen(args.program, stdin=subprocess.PIPE)
    try:
        for line in args.line:
            time.sleep(args.delay)
            process.stdin.write((line + "\n").encode("utf-8"))
            process.stdin.flush()
        if args.close:
            process.stdin.close()
    except OSError:
        pass                    # (the program ended before reading them all)
    return process.wait()


if __name__ == "__main__":
    sys.exit(main())
