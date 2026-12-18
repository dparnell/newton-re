#!/usr/bin/env bash
# openssl-android.sh - a static OpenSSL 3 for the Android build, so it has
# TLS (mail, and ipps:// printers).
#
# Android gives an application no OpenSSL of its own to link (its BoringSSL
# is private), so this builds one into libnewton.so: the release's source
# from github.com/openssl, its SHA-256 checked, configured for android-arm64
# without what newton does not use, and made by the NDK's own clang and make
# (perl is needed; nothing is installed on the machine).  The certificates
# it trusts are the tablet's (print/host/tls/HostTLS.cpp).
#
# Usage:
#   ANDROID_NDK_HOME=<ndk> tools/android/openssl-android.sh [dir]
#       dir      default tmp/openssl-android (git-ignored)
# Output: <dir>/include and <dir>/lib/libssl.a, libcrypto.a, and the CMake
# options for the Android build (docs/host-android.md, "TLS").
# A newer release: change version and sha256 together (the release page's
# openssl-<version>.tar.gz.sha256).

set -euo pipefail
version=3.0.18
sha256=d80c34f5cf902dccf1f1b5df5ebb86d0392e37049e5d73df1b3abae72e4ffe8b
repo="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
dir="${1:-$repo/tmp/openssl-android}"
: "${ANDROID_NDK_HOME:?the NDK directory}"
export ANDROID_NDK_ROOT="$ANDROID_NDK_HOME"
host="$(ls "$ANDROID_NDK_HOME/toolchains/llvm/prebuilt" | head -n 1)"
export PATH="$ANDROID_NDK_HOME/toolchains/llvm/prebuilt/$host/bin:$ANDROID_NDK_HOME/prebuilt/$host/bin:$PATH"

mkdir -p "$dir"
dir="$(cd "$dir" && pwd)"
cd "$dir"
tar="openssl-$version.tar.gz"
[ -f "$tar" ] || curl -fsSLO "https://github.com/openssl/openssl/releases/download/openssl-$version/$tar"
if command -v sha256sum > /dev/null; then sum="$(sha256sum "$tar")"; else sum="$(shasum -a 256 "$tar")"; fi
[ "${sum%% *}" = "$sha256" ] || { echo "openssl-android: $tar is not the release's (SHA-256 $sum)" >&2; exit 1; }
rm -rf "openssl-$version" include lib
tar xzf "$tar"
cd "openssl-$version"
perl Configure android-arm64 -D__ANDROID_API__=26 no-shared no-tests no-engine no-legacy no-comp no-ssl3 no-dtls \
	--prefix="$dir" --libdir=lib --openssldir=/nonexistent > ../configure.log 2>&1
make -j"$(getconf _NPROCESSORS_ONLN)" build_libs > ../build.log 2>&1
make install_dev >> ../build.log 2>&1

echo "openssl-android: OpenSSL $version (arm64, static) in $dir"
echo "  -DOPENSSL_ROOT_DIR=$dir -DOPENSSL_INCLUDE_DIR=$dir/include -DOPENSSL_SSL_LIBRARY=$dir/lib/libssl.a -DOPENSSL_CRYPTO_LIBRARY=$dir/lib/libcrypto.a"
