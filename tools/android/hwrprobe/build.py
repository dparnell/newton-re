#!/usr/bin/env python3
"""Build the handwriting-service probe (hwrprobe.cpp, README.md) into an APK.

    python3 tools/android/hwrprobe/build.py -o <out.apk> <file.strokes>...

Inputs:  stroke files (README.md), packed as assets; ANDROID_HOME (the SDK's
         build-tools and a platform), ANDROID_NDK_HOME, a JDK on PATH and
         ~/.android/debug.keystore (tools/android/build_apk.py makes one).
Output:  a signed APK, package re.newton.hwrprobe.  Stroke files are somebody's
         handwriting: do not commit them or the APK.
"""
import argparse, glob, os, subprocess, tempfile, zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument("strokes", nargs="+")
ap.add_argument("-o", "--out", required=True)
args = ap.parse_args()
sdk, ndk = os.environ["ANDROID_HOME"], os.environ["ANDROID_NDK_HOME"]
tools = sorted(glob.glob(sdk + "/build-tools/*"))[-1]
jar = sorted(glob.glob(sdk + "/platforms/android-*/android.jar"))[-1]
clang = glob.glob(ndk + "/toolchains/llvm/prebuilt/*/bin/aarch64-linux-android31-clang++")[0]
run = lambda *c: subprocess.run(c, check=True)
with tempfile.TemporaryDirectory() as w:
    run(clang, "-std=c++17", "-O2", "-Wall", "-fPIC", "-shared", "-static-libstdc++", "-s", "-o", w + "/libhwrprobe.so",
        HERE + "/hwrprobe.cpp", "-landroid", "-llog", "-lbinder_ndk")
    run(tools + "/aapt2", "link", "--manifest", HERE + "/AndroidManifest.xml", "-I", jar, "-o", w + "/base.apk")
    with zipfile.ZipFile(w + "/base.apk", "a", zipfile.ZIP_DEFLATED) as z:
        z.write(w + "/libhwrprobe.so", "lib/arm64-v8a/libhwrprobe.so")
        for s in args.strokes:
            z.write(s, "assets/" + os.path.basename(s))
    run(tools + "/zipalign", "-f", "-p", "4", w + "/base.apk", w + "/al.apk")
    run(tools + "/apksigner", "sign", "--ks", os.path.expanduser("~/.android/debug.keystore"), "--ks-pass", "pass:android",
        "--key-pass", "pass:android", "--out", args.out, w + "/al.apk")
print(args.out, os.path.getsize(args.out), "bytes")
