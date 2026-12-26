#!/usr/bin/env python3
"""Put newton together as an AppLoad application for a reMarkable Paper Pro
(docs/host-remarkable.md):

    python tools/remarkable/package.py --newton <aarch64 newton> --objects <romsrc-objects.bin> -o tmp/rmpp-app/newton
        [--display 320x480] [--scale 3] [--name Newton] [--old-appload] [--direct]

OUT/ then holds

    newton, romsrc-objects.bin   the program and what it boots from (the
                                 object file is the same bytes on every host)
    english-words.bin            the word chooser's counts (src/recognition/data)
    run.sh                       what AppLoad starts: newton on the internal
                                 store /home/root/newton-data/internal.store,
                                 its output appended to newton.log beside it,
                                 the pen recorded to pen-<stamp>.log and the
                                 store as it was copied to store-<stamp>.store
                                 (the last ten kept) at each start
    external.manifest.json       AppLoad's description: qtfb on, full screen,
                                 turning with the tablet (AppLoad v0.6.0 on;
                                 --old-appload for an earlier one), the pen
                                 read directly
    icon.png                     the launcher's icon (tools/remarkable/icon.py)
    inkreader/                   with --inkreader: our own handwriting reader's
                                 network, model.bin, and words, words.tsv: the
                                 build's, beside --newton, or with --inkreader
                                 FOLDER the network there
                                 (docs/recognition/ink-reader.md)

With --direct newton drives the panel itself (the Paper Pro Move;
docs/host-remarkable.md, "The panel without AppLoad"): "Fast screen" on
the Screen page of Prefs turns that off and on, from the next start): run.sh
has systemd run newton as a unit of its own, newton-direct, which stops xochitl - and AppLoad
with it - and whose ExecStopPost starts it again however newton ended.

Copied to /home/root/xovi/exthome/appload/<dir>, it shows in AppLoad's
launcher.
"""
import argparse
import json
import os
import shutil
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
# the word chooser's counts of English (src/recognition/WordChooser.h), which newton looks for beside its objects
WORDS = os.path.join(HERE, "../../src/recognition/data/english-words.bin")
sys.path.insert(0, HERE)
from icon import newton_icon  # noqa: E402

RUN_SH = """#!/bin/sh
# Newton OS on the reMarkable (docs/host-remarkable.md) - started by AppLoad
# (with QTFB_KEY set, unless newton drives the panel itself); the store and the log live in /home/root/newton-data/<app>
cd "$(dirname "$0")"
DATA=/home/root/newton-data/$(basename "$PWD")     # one store per app: each display size calibrates its own pen
mkdir -p "$DATA/printed"
STAMP=$(date +%Y%m%d-%H%M%S)
echo "--- $(date) newton starting, pid $$" >> "$DATA/newton.log"
# the store as it was before this session, beside its pen log, so that the
# session can be replayed over it exactly (src/host/demo/penreplay.ns); the
# last ten kept
if [ -f "$DATA/internal.store" ]; then
    cp "$DATA/internal.store" "$DATA/store-$STAMP.store"
    [ -f "$DATA/internal.store.host" ] && cp "$DATA/internal.store.host" "$DATA/store-$STAMP.store.host"
    ls -1r "$DATA"/store-*.store | tail -n +11 | while read old; do rm -f "$old" "$old.host"; done
fi
# the window's tracing and snapshots (kill -USR2 <pid> writes $DATA/panel-N.pgm)
export NEWTON_RM_TRACE=1 NEWTON_RM_SNAPDIR="$DATA" NEWTON_RM_PENLOG="$DATA/pen-$STAMP.log"
# a test script left in $DATA runs at boot (docs/host-remarkable.md)
[ -f "$DATA/script.ns" ] && set -- --script "$DATA/script.ns" "$@"
exec ./newton --objects romsrc-objects.bin --display {display}{scale} --store "$DATA/internal.store" \\
    --print-dir "$DATA/printed" "$@" >> "$DATA/newton.log" 2>&1
"""

# --direct's first lines: whichever way the Screen page of Prefs says
# ("Fast screen", kept beside the store; on until it is turned off).  AppLoad's
# child would die with xochitl, so systemd runs this script again as a unit of
# its own, which stops xochitl first
DIRECT_SH = """cd "$(dirname "$0")"
# the panel newton's own, unless Prefs (Screen, "Fast screen") says not: run
# again as a unit of its own, xochitl stopped while it runs and started again
# however it ends
export NEWTON_RM_DIRECT=1
FAST=$(sed -n 's/^directScreen=//p' "/home/root/newton-data/$(basename "$PWD")/internal.store.host" 2> /dev/null)
if [ -z "$NEWTON_RM_PANEL_DRIVER" ] && [ "$FAST" != 0 ]; then
    unset LD_PRELOAD
    systemctl reset-failed newton-direct 2> /dev/null
    exec systemd-run --collect --unit=newton-direct --setenv=NEWTON_RM_PANEL_DRIVER=epaper --setenv=HOME=/home/root \\
        -p TimeoutStopSec=20 -p "ExecStopPost=/bin/sh -c 'systemctl reset-failed xochitl; systemctl start xochitl; sleep 5; echo newton > /sys/power/wake_unlock'" \\
        /bin/sh "$PWD/run.sh"
fi
if [ -n "$NEWTON_RM_PANEL_DRIVER" ]; then
    # (the tablet suspends whenever nobody holds a wake lock, and xochitl's
    # goes with it: newton's own, which newton holds on to)
    echo newton > /sys/power/wake_lock
    systemctl stop xochitl
    sleep 1
fi
"""


def reader_files(newton, folder):
    """The ink reader's files: the network from the folder, or with none ('') the build's, beside newton; its
    credits, where it has them; the words the build made, else the folder's"""
    built = os.path.join(os.path.dirname(newton), "inkreader")
    folder = folder or built
    words = os.path.join(built, "words.tsv")
    files = [os.path.join(folder, "model.bin"), words if os.path.isfile(words) else os.path.join(folder, "words.tsv")]
    terms = os.path.join(folder, "CREDITS.txt")
    return files + [terms] * os.path.isfile(terms)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--newton", required=True)
    parser.add_argument("--objects", required=True)
    parser.add_argument("-o", "--out", required=True)
    parser.add_argument("--display", default="810x1080")      # the Paper Pro panel at 2x - 1:1 (1620x2160) is too small to use
    parser.add_argument("--scale", type=int, default=0,
                        help="panel pixels to a display pixel (newton's --scale; the Move's 318x564 wants 3)")
    parser.add_argument("--name", default="Newton")
    parser.add_argument("--old-appload", action="store_true",
                        help="for an AppLoad before v0.6.0 (September 2026): no supportsRotation, newton portrait unless "
                             "NEWTON_RM_ORIENTATION says otherwise")
    parser.add_argument("--direct", action="store_true",
                        help="newton drives the panel itself, with xochitl and AppLoad stopped while it runs (the Move)")
    parser.add_argument("--inkreader", metavar="FOLDER", nargs="?", const="",
                        help="our own handwriting reader's files, put in inkreader/: the build's beside --newton, or the "
                             "model.bin of a folder (and its words.tsv, where the build made none)")
    parser.add_argument("--env", action="append", default=[], metavar="NAME=VALUE",
                        help="an environment variable for newton (the window's NEWTON_RM_* settings, docs/host-remarkable.md)")
    args = parser.parse_args()
    os.makedirs(args.out, exist_ok=True)
    shutil.copy(args.newton, os.path.join(args.out, "newton"))
    shutil.copy(args.objects, os.path.join(args.out, "romsrc-objects.bin"))
    shutil.copy(WORDS, os.path.join(args.out, "english-words.bin"))
    if args.inkreader is not None:
        os.makedirs(os.path.join(args.out, "inkreader"), exist_ok=True)
        for path in reader_files(args.newton, args.inkreader):
            shutil.copy(path, os.path.join(args.out, "inkreader"))
    with open(os.path.join(args.out, "run.sh"), "w", newline="\n") as f:
        script = RUN_SH
        if args.direct:
            script = script.replace('cd "$(dirname "$0")"\n', DIRECT_SH, 1)
        f.write(script.format(display=args.display, scale=" --scale %d" % args.scale if args.scale else ""))
    manifest = {"name": args.name, "application": "run.sh", "qtfb": True, "disablesWindowedMode": True}
    # the Marker read from its own device, its points mapped by what AppLoad's
    # pen events show (remarkable/PenFit.h): AppLoad's own come bunched
    # behind xochitl's redraws, which made jagged ink
    manifest["environment"] = {"NEWTON_RM_PEN": "evdev"}
    if not args.old_appload:
        # AppLoad v0.6.0 on shows the framebuffer square on the glass however
        # the tablet is turned and says which way: the Newton's screen turns
        # to match as it runs - landscape with the type folio
        # (docs/host-remarkable.md, "Rotation")
        manifest["supportsRotation"] = True
        manifest["environment"]["NEWTON_RM_ORIENTATION"] = "appload"
    for setting in args.env:
        name, _, value = setting.partition("=")
        manifest.setdefault("environment", {})[name] = value
    with open(os.path.join(args.out, "external.manifest.json"), "w", newline="\n") as f:
        json.dump(manifest, f, indent=2)
        f.write("\n")
    newton_icon(os.path.join(args.out, "icon.png"))
    # (scp from Windows does not carry the executable bit: AppLoad then
    # starts run.sh, which cannot exec newton, and the application closes
    # at once with nothing in its log)
    name = os.path.basename(os.path.normpath(args.out))
    print("package: %s - copy it to /home/root/xovi/exthome/appload/ and make it executable there:\n"
          "  scp -r %s root@10.11.99.1:/home/root/xovi/exthome/appload/\n"
          "  ssh root@10.11.99.1 chmod +x /home/root/xovi/exthome/appload/%s/newton /home/root/xovi/exthome/appload/%s/run.sh"
          % (args.out, args.out, name, name))


if __name__ == "__main__":
    main()
