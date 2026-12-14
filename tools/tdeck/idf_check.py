#!/usr/bin/env python3
"""Whether the ESP32-S3 build's source list (src/host/esp32/main/
newton_sources.cmake, made by idf_sources.py) holds everything its sources
ask for, without an ESP-IDF build.

    python tools/tdeck/idf_check.py <a Linux desktop build directory, built>
        [--component src/host/esp32/main]

The listed sources' symbols are read from the desktop build's objects (nm).
One that is undefined among them, and that the desktop defines in a source
the list does not have, is a source the list wants - unless the board's own
files beside the list name it, or the component's CMakeLists.txt compiles
that source itself (the host's panels, MeshCore).

Prints each source wanted, with what asks for it; exit status 1 when there
is one.  It is the desktop's code that is read: what differs under
ESP_PLATFORM is not seen, and nothing is compiled.  Standard library, and
nm on PATH.
"""

import argparse
import glob
import os
import re
import subprocess
import sys


def symbols(path):
    defined, wanted = set(), set()
    out = subprocess.run(["nm", "-C", path], capture_output=True, text=True, check=True).stdout
    for line in out.splitlines():
        m = re.match(r"\s*[0-9a-f]*\s+([A-Za-z])\s+(.*)", line)
        if m:
            (wanted if m[1] == "U" else defined).add(m[2])
    return defined, wanted


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("build")
    parser.add_argument("--component", default="src/host/esp32/main")
    args = parser.parse_args(argv)

    objects = {}						# a source, relative to src/: its object
    for at, _, names in os.walk(args.build):
        for n in names:
            if n.endswith(".o") and "/ns64/" not in at.replace(os.sep, "/") + "/":	# (newton64's)
                path = os.path.join(at, n)
                m = re.match(r"(.*?)/?CMakeFiles/[^/]+\.dir/(.*)\.o$", os.path.relpath(path, args.build).replace(os.sep, "/"))
                if m:
                    objects.setdefault(os.path.normpath(os.path.join(m[1], m[2])).replace(os.sep, "/"), path)

    text = open(os.path.join(args.component, "newton_sources.cmake")).read()
    listed = set(re.search(r"set\(NEWTON_SOURCES\n(.*?)\)", text, re.S).group(1).split())
    for f in glob.glob(os.path.join(args.component, "forwarded", "*.cpp")):
        listed.add(re.search(r"src/(\S+) under", open(f).read()).group(1))
    cmake = open(os.path.join(args.component, "CMakeLists.txt")).read()
    cmake = cmake.replace("${NEWTON_SRC}/", "").replace("${MESHCORE}/", "thirdparty/meshcore/")
    # (the host's panels are text made into <name>Source.cpp by each build)
    listed |= {s for s in objects if s in cmake
               or s.endswith("Source.cpp") and "${CMAKE_CURRENT_BINARY_DIR}/" + os.path.basename(s) in cmake}
    board = "".join(open(f, errors="replace").read() for f in glob.glob(os.path.join(args.component, "*.cpp")))

    defined, wanted = set(), {}
    unseen = sorted(s for s in listed if s not in objects)
    for s in sorted(listed - set(unseen)):
        d, w = symbols(objects[s])
        defined |= d
        for name in w:
            wanted.setdefault(name, s)
    missing = {}
    for s in sorted(set(objects) - listed):
        if "/tests/" in s:
            continue
        for name in symbols(objects[s])[0] & (wanted.keys() - defined):
            plain = re.split(r"[(\[]", name)[0].split("::")[-1]
            if not re.search(r"\b" + re.escape(plain) + r"\b", board):
                missing.setdefault(s, []).append((name, wanted[name]))
    for s in unseen:
        print(f"{s}: no object in {args.build}")
    for s, names in missing.items():
        print(f"{s}: wanted for")
        for name, by in names[:5]:
            print(f"    {name[:90]} ({by})")
    print(f"idf_check: {len(listed)} sources, {len(missing)} wanted and not listed")
    return 1 if missing or unseen else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
