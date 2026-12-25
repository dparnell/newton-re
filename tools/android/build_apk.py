#!/usr/bin/env python3
"""Pack newton for an Android tablet into an APK (docs/host-android.md).

Purpose: the Android build's libnewton.so (cmake target newton_android) and the
object file the Newton boots from (target romsrc) into one signed APK, by the
Android SDK's own command line tools - no Gradle: the application is a
NativeActivity (tools/android/AndroidManifest.xml).  No Java code on purpose:
an APK with a classes.dex made Play Protect warn on the Viwoods AiPaper Mini.

Inputs:  --lib <libnewton.so>          build/android/host/libnewton.so
         --objects <romsrc-objects.bin> build/android/romsrc-objects.bin
         --words <english-words.bin>   default src/recognition/data/english-words.bin (the word chooser's counts)
         --out <file.apk>              default build/android/newton.apk
         --sdk <dir>                   the Android SDK (default $ANDROID_HOME, else ~/Library/Android/sdk)
         --ndk <dir>                   the NDK, for llvm-strip (default $ANDROID_NDK_HOME, else /opt/homebrew/share/android-ndk)
         --keystore <file>             the signing key (default ~/.android/debug.keystore, made when missing)
Output:  the signed, aligned APK; `adb install -r <file.apk>` puts it on a tablet and
         `adb logcat -s newton` shows what the machine prints.
Needs:   the SDK's build-tools (aapt2, zipalign, apksigner) and platforms/android-28 or later, a JDK
         (keytool, java).

    python3 tools/android/build_apk.py --lib build/android/host/libnewton.so \
        --objects build/android/romsrc-objects.bin
"""

import argparse
import glob
import os
import shutil
import subprocess
import sys
import tempfile
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "../remarkable"))
from package import reader_files  # noqa: E402
ABI = "arm64-v8a"


def newest(pattern):
    found = sorted(glob.glob(pattern), key=lambda p: [int(x) if x.isdigit() else x for x in p.replace("-", ".").split(".")])
    if not found:
        sys.exit("nothing matches " + pattern)
    return found[-1]


def run(*cmd):
    print("+", " ".join(cmd))
    subprocess.run(cmd, check=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--lib", default="build/android/host/libnewton.so")
    ap.add_argument("--objects", default="build/android/romsrc-objects.bin")
    ap.add_argument("--words", default=os.path.join(HERE, "../../src/recognition/data/english-words.bin"),
                    help="the word chooser's counts")
    ap.add_argument("--inkreader", metavar="FOLDER", nargs="?", const="",
                    help="our own handwriting reader's files: the build's beside --lib, or the model.bin of a folder (and its "
                         "words.tsv, where the build made none); docs/recognition/ink-reader.md, \"Its files\"")
    ap.add_argument("--out", default="build/android/newton.apk")
    ap.add_argument("--sdk", default=os.environ.get("ANDROID_HOME") or os.path.expanduser("~/Library/Android/sdk"))
    ap.add_argument("--ndk", default=os.environ.get("ANDROID_NDK_HOME") or "/opt/homebrew/share/android-ndk")
    ap.add_argument("--diag", action="store_true", help="a diagnostic APK: shows a report of the display's device nodes for 100 s at start")
    ap.add_argument("--overlay", action="store_true", help="the Viwoods writing overlay while the pen is down (experimental)")
    ap.add_argument("--target-sdk", help="targetSdkVersion in place of the manifest's (30: the fast ink wants it)")
    ap.add_argument("--keystore", default=os.path.expanduser("~/.android/debug.keystore"))
    args = ap.parse_args()

    tools = newest(os.path.join(args.sdk, "build-tools", "*"))
    jar = newest(os.path.join(args.sdk, "platforms", "android-*", "android.jar"))
    strip = glob.glob(os.path.join(args.ndk, "toolchains/llvm/prebuilt/*/bin/llvm-strip"))
    if not strip:
        sys.exit("no llvm-strip in the NDK " + args.ndk)

    if not os.path.exists(args.keystore):
        os.makedirs(os.path.dirname(args.keystore), exist_ok=True)
        run("keytool", "-genkeypair", "-keystore", args.keystore, "-storepass", "android", "-keypass", "android",
            "-alias", "androiddebugkey", "-keyalg", "RSA", "-keysize", "2048", "-validity", "10000",
            "-dname", "CN=Android Debug,O=Android,C=US")

    work = tempfile.mkdtemp(prefix="newton-apk-")
    try:
        stripped = os.path.join(work, "libnewton.so")
        run(strip[0], "--strip-unneeded", "-o", stripped, args.lib)
        base = os.path.join(work, "base.apk")
        manifest = os.path.join(HERE, "AndroidManifest.xml")
        if args.target_sdk:
            text = open(manifest).read()
            text = text.replace('android:targetSdkVersion="30"', 'android:targetSdkVersion="%s"' % (args.target_sdk or 30))
            if args.target_sdk:
                text = text.replace('<activity\n', '<activity\n            android:exported="true"\n')
            manifest = os.path.join(work, "AndroidManifest.xml")
            open(manifest, "w").write(text)
        run(os.path.join(tools, "aapt2"), "link", "--manifest", manifest, "-I", jar, "-o", base)
        unaligned = os.path.join(work, "unaligned.apk")
        with zipfile.ZipFile(base) as src, zipfile.ZipFile(unaligned, "w", zipfile.ZIP_DEFLATED) as dst:
            for item in src.infolist():
                dst.writestr(item, src.read(item.filename))
            dst.write(stripped, "lib/%s/libnewton.so" % ABI)
            dst.write(args.objects, "assets/romsrc-objects.bin")
            dst.write(args.words, "assets/english-words.bin")
            for path in reader_files(args.lib, args.inkreader) if args.inkreader is not None else ():
                dst.write(path, "assets/inkreader-" + os.path.basename(path))
            if args.overlay:
                dst.writestr("assets/overlay.flag", "overlay")
            if args.diag:
                dst.writestr("assets/diag.flag", "diag")
        aligned = os.path.join(work, "aligned.apk")
        run(os.path.join(tools, "zipalign"), "-f", "-p", "4", unaligned, aligned)
        os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
        run(os.path.join(tools, "apksigner"), "sign", "--ks", args.keystore, "--ks-pass", "pass:android",
            "--key-pass", "pass:android", "--out", args.out, aligned)
        run(os.path.join(tools, "apksigner"), "verify", args.out)
        print("%s: %.1f MB" % (args.out, os.path.getsize(args.out) / 1e6))
    finally:
        shutil.rmtree(work, ignore_errors=True)


if __name__ == "__main__":
    main()
