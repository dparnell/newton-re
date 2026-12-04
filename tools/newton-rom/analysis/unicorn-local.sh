#!/usr/bin/env bash
# unicorn-local.sh - the Unicorn ARM emulator and capstone for the ROM tools,
# without root and without pip.
#
# rosettarom.py (the ROM's Rosetta engine run in an emulator) needs the
# Python `unicorn` package; romdisasm.py and framewalk.py need `capstone`.
# Where they can be installed the ordinary way, do that instead
# (`sudo apt install python3-unicorn python3-capstone`, or pip into a venv)
# and ignore this script.  Where neither root nor pip is to hand (the
# owner's Ubuntu 24.04 machine), this fetches the distribution's own .deb
# packages with `apt-get download` (no root needed), unpacks them into a
# directory of their own, and runs Python with that directory on its paths.
#
# Usage:
#   tools/newton-rom/analysis/unicorn-local.sh setup [dir]
#       fetch and unpack the packages into dir (default tmp/uc, git-ignored)
#   tools/newton-rom/analysis/unicorn-local.sh python [args...]
#       run python3 with them, e.g.
#       tools/newton-rom/analysis/unicorn-local.sh python \
#           tools/newton-rom/analysis/rosettarom.py build/MP2x00US calls.txt -o rom.txt
#   tools/newton-rom/analysis/unicorn-local.sh path
#       print this script's path, for -DNEWTON_UNICORN_PYTHON=... (see
#       src/recognition/tools/CMakeLists.txt: ctest tools.RosettaCalls then
#       runs the ROM side too)
#
# UNICORN_LOCAL_DIR overrides the directory for `python`.  Python 3.12 has no
# `distutils`, which the packaged unicorn 2.0.1 imports only to find its
# library; a two-line stand-in is written beside the packages, and
# LIBUNICORN_PATH says where the library really is.

set -euo pipefail
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
repo="$(cd "$here/../../.." && pwd)"
dir="${UNICORN_LOCAL_DIR:-$repo/tmp/uc}"

case "${1:-}" in
setup)
	dir="${2:-$dir}"
	mkdir -p "$dir/debs" "$dir/root" "$dir/shim/distutils"
	cd "$dir/debs"
	unicorn_lib=libunicorn2t64
	apt-cache show "$unicorn_lib" >/dev/null 2>&1 || unicorn_lib=libunicorn2
	apt-get download python3-unicorn "$unicorn_lib" python3-capstone libcapstone4
	for d in *.deb; do dpkg -x "$d" "$dir/root"; done
	: > "$dir/shim/distutils/__init__.py"
	printf 'def get_python_lib(*a, **k):\n    return %r\n' \
		"$dir/root/usr/lib/python3/dist-packages" > "$dir/shim/distutils/sysconfig.py"
	echo "unicorn-local: unpacked into $dir"
	;;
python)
	shift
	lib="$dir/root/usr/lib/x86_64-linux-gnu"
	[ -d "$lib" ] || lib="$(dirname "$(find "$dir/root" -name 'libunicorn.so*' | head -1)")"
	export LD_LIBRARY_PATH="$lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
	export LIBUNICORN_PATH="$lib"
	export PYTHONPATH="$dir/shim:$dir/root/usr/lib/python3/dist-packages${PYTHONPATH:+:$PYTHONPATH}"
	export PYTHONDONTWRITEBYTECODE=1
	exec python3 "$@"
	;;
path)
	echo "$here/unicorn-local.sh"
	;;
*)
	sed -n '2,/^$/p' "$0" | sed 's/^# \{0,1\}//'
	exit 2
	;;
esac
