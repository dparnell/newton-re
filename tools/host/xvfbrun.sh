#!/bin/sh
# xvfbrun.sh - run a command on a private, invisible X display (Xvfb).
#
# Purpose: the ctests that need newton's X11 window (host.NewtonWindowPen,
# host.NewtonWindowDrop, host.NewtonWindowShows, host.NewtonShutDown.window)
# run through this on Linux, so that no test opens a window on the desktop
# of whoever runs ctest, and so that they work where there is no desktop at
# all.  Each run starts its own Xvfb, which picks a free display number
# itself (-displayfd), so tests running in parallel (ctest -j) never meet.
#
# Inputs:  the command and its arguments; XVFB (default: Xvfb on PATH) and
#          XVFB_SCREEN (default 1280x1024x24) may be set.
# Outputs: the command's output and exit status; 77 (ctest's skip code) if
#          Xvfb cannot be started.
#
# Invocation (src/host/CMakeLists.txt adds it when Xvfb is found and
# NEWTON_TEST_XVFB is on):
#
#     tools/host/xvfbrun.sh build/host/host/newton --display 320x480 ...

XVFB=${XVFB:-Xvfb}
XVFB_SCREEN=${XVFB_SCREEN:-1280x1024x24}

if [ $# -eq 0 ]; then
	echo "usage: xvfbrun.sh command [argument...]" >&2
	exit 2
fi

dir=$(mktemp -d "${TMPDIR:-/tmp}/xvfbrun.XXXXXX") || exit 77
fifo="$dir/display"
mkfifo "$fifo" || { rmdir "$dir"; exit 77; }

# Xvfb writes the display number it took to fd 3 once it takes connections
"$XVFB" -displayfd 3 -screen 0 "$XVFB_SCREEN" -nolisten tcp -noreset 3>"$fifo" 2>"$dir/log" &
xvfb=$!
read -r number <"$fifo"
rm -f "$fifo"
if [ -z "$number" ]; then
	echo "xvfbrun: Xvfb did not start:" >&2
	cat "$dir/log" >&2
	rm -rf "$dir"
	exit 77
fi

DISPLAY=":$number"
export DISPLAY
unset WAYLAND_DISPLAY

# the command runs in the background so that a signal (ctest's timeout)
# reaches the trap, which stops the command and Xvfb rather than leaving
# them behind
stop() {
	[ -n "$child" ] && kill "$child" 2>/dev/null
	kill "$xvfb" 2>/dev/null
	rm -rf "$dir"
	exit 143
}
trap stop HUP INT TERM
"$@" &
child=$!
wait "$child"
status=$?
child=

kill "$xvfb" 2>/dev/null
wait "$xvfb" 2>/dev/null
rm -rf "$dir"
exit $status
