#!/usr/bin/env bash
# wincheck.sh - whether the tree builds for Windows, asked on Linux.
#
# The working tree's tracked and new files are copied to a directory of
# their own and cross-built for x86-64 Windows with zig (the release's
# toolchain, src/cmake/zig-toolchain.cmake; Schannel for TLS).  The copy
# imitates Windows' case-insensitive file system: each header whose name has
# a capital gets a lower-case link beside it, so that a C++ header that
# reaches <locale.h> finds src/intl/Locale.h, as it does there (CLAUDE.md's
# rule on <map>, <string> and <vector>; <chrono> and <thread> do it too -
# 47d876fe).  It builds; it does not run anything.
#
# Usage:
#   tools/host/wincheck.sh <newtonscript> [dir]
#       newtonscript  one built for this machine (build/host/host/newtonscript):
#                     it compiles romsrc/ into the object file
#       dir           default tmp/wincheck (git-ignored; kept, so that the
#                     next check builds only what changed)
# zig 0.16, cmake, ninja, rsync and python3 on PATH.
# Output: <dir>/build/host/newton.exe, the log in <dir>/build.log, each file
# that failed with its first errors; exit status 1 when one did.

set -euo pipefail
repo="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
[ $# -ge 1 ] || { sed -n '2,/^$/s/^# \{0,1\}//p' "$0" >&2; exit 2; }
newtonscript="$(realpath "$1")"
dir="${2:-$repo/tmp/wincheck}"
mkdir -p "$dir/tree"
dir="$(cd "$dir" && pwd)"

cd "$repo"
git ls-files -co --exclude-standard -- src romsrc tools | while IFS= read -r f; do
	if [ -e "$f" ]; then printf '%s\n' "$f"; fi
done > "$dir/files"
rsync -a --files-from="$dir/files" ./ "$dir/tree/"
python3 - "$dir" <<'PY'
import os, sys
d = sys.argv[1]
keep = {l.rstrip("\n") for l in open(d + "/files")}
links = 0
for at, _, names in os.walk(d + "/tree"):
    here = set(names)
    for n in names:
        p = os.path.join(at, n)
        if os.path.islink(p):
            if not os.path.exists(p):
                os.remove(p)
            continue
        if os.path.relpath(p, d + "/tree") not in keep:
            os.remove(p)				# (gone from the tree since the last check)
        elif n.endswith(".h") and n != n.lower():
            links += 1
            if n.lower() not in here:
                os.symlink(n, os.path.join(at, n.lower()))
print(f"wincheck: {len(keep)} files, {links} headers answering to lower case too")
PY

# (no ROM image: the tests that read one only want it to run)
[ -f "$dir/build/build.ninja" ] || cmake -G Ninja -S "$dir/tree/src" -B "$dir/build" \
	-DCMAKE_TOOLCHAIN_FILE="$dir/tree/src/cmake/zig-toolchain.cmake" -DZIG_TARGET=x86_64-windows-gnu \
	-DCMAKE_SYSTEM_NAME=Windows -DCMAKE_SYSTEM_PROCESSOR=x86_64 -DCMAKE_BUILD_TYPE=Release \
	-DNEWTON_HOST_NEWTONSCRIPT="$newtonscript" > "$dir/configure.log" 2>&1 \
	|| { tail -n 20 "$dir/configure.log"; exit 1; }
if cmake --build "$dir/build" -- -k 0 > "$dir/build.log" 2>&1; then
	echo "wincheck: it builds for Windows ($dir/build/host/newton.exe)"
else
	grep -E '^FAILED|error:' "$dir/build.log" | cut -c1-200 | head -n 40
	echo "wincheck: $(grep -c '^FAILED' "$dir/build.log") steps failed ($dir/build.log)"
	exit 1
fi
