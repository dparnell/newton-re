#!/usr/bin/env bash
# openssl-arm64.sh - an aarch64 OpenSSL 3 to build the reMarkable's newton
# against, so it has TLS (ipps:// printers, and mail).
#
# The tablet has OpenSSL 3 of its own (libssl.so.3 and libcrypto.so.3 in
# /usr/lib: 3.5.7 on the Paper Pro Move's OS 6.0.112, 2026-12-04) and a
# bundle of CA certificates (/etc/ssl/certs/ca-certificates.crt).  newton is
# linked against those by their names (libssl.so.3, libcrypto.so.3; OpenSSL
# 3 keeps one ABI across its 3.x releases), so nothing is installed on the
# tablet: only the headers and the link libraries are needed here.  This
# fetches Ubuntu's arm64 packages of them from Launchpad (over https, which
# ports.ubuntu.com does not answer; no root, no apt architecture added) and
# unpacks them into a directory of their own.  The release workflow's
# reMarkable job runs it too (.github/workflows/release.yml).
#
# Usage:
#   tools/remarkable/openssl-arm64.sh [dir] [version]
#       dir      default tmp/openssl-arm64 (git-ignored)
#       version  the Ubuntu package version (default: what apt-cache knows
#                for this machine's libssl-dev, e.g. 3.0.13-0ubuntu3.18)
#
# It prints the CMake options for the tablet build, e.g.
#   cmake -S src -B build/remarkable ... \
#       -DOPENSSL_ROOT_DIR=<dir> -DOPENSSL_INCLUDE_DIR=<dir>/include \
#       -DOPENSSL_SSL_LIBRARY=<dir>/lib/libssl.so \
#       -DOPENSSL_CRYPTO_LIBRARY=<dir>/lib/libcrypto.so
# (OPENSSL_ROOT_DIR so that src/print/CMakeLists.txt looks for OpenSSL in a
# cross build at all; the files given as well, since the toolchain's find
# root mode ONLY would look for them under a target root).
# docs/host-remarkable.md, "TLS on the tablet".

set -euo pipefail
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
repo="$(cd "$here/../.." && pwd)"
dir="${1:-$repo/tmp/openssl-arm64}"
version="${2:-}"
if [ -z "$version" ]; then
	version="$(apt-cache show libssl-dev 2>/dev/null | sed -n 's/^Version: //p' | head -n 1)"
fi
[ -n "$version" ] || { echo "openssl-arm64: give the package version (no apt-cache here)" >&2; exit 2; }

base="https://launchpad.net/ubuntu/+archive/primary/+files"
mkdir -p "$dir/debs" "$dir/root"
cd "$dir/debs"
fetch() {
	[ -f "$1" ] || { curl -fsSL --retry 3 --proto '=https' -o "$1.part" "$base/$1" && mv "$1.part" "$1"; }
}
# the library's package: libssl3 up to Ubuntu 23.10 (3.0.2 on 22.04, the
# release's runner), libssl3t64 since
case "$version" in
	3.0.[0-9]-* | 3.0.10-*) lib=libssl3 ;;
	*) lib=libssl3t64 ;;
esac
for pkg in libssl-dev "$lib"; do
	deb="${pkg}_${version}_arm64.deb"
	fetch "$deb"
	dpkg -x "$deb" "$dir/root"
done

# one include directory (the headers and the architecture's opensslconf.h)
# and the two link libraries, by the names the tablet has
rm -rf "$dir/include" "$dir/lib"
mkdir -p "$dir/include" "$dir/lib"
cp -r "$dir/root/usr/include/openssl" "$dir/include/"
cp "$dir/root/usr/include/aarch64-linux-gnu/openssl/"*.h "$dir/include/openssl/"
cp "$dir/root/usr/lib/aarch64-linux-gnu/libssl.so.3" "$dir/root/usr/lib/aarch64-linux-gnu/libcrypto.so.3" "$dir/lib/"
ln -sf libssl.so.3 "$dir/lib/libssl.so"
ln -sf libcrypto.so.3 "$dir/lib/libcrypto.so"

echo "openssl-arm64: OpenSSL $version (arm64) in $dir"
echo "  -DOPENSSL_ROOT_DIR=$dir -DOPENSSL_INCLUDE_DIR=$dir/include -DOPENSSL_SSL_LIBRARY=$dir/lib/libssl.so -DOPENSSL_CRYPTO_LIBRARY=$dir/lib/libcrypto.so"
