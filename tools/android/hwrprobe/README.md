# hwrprobe: the Boox's handwriting service asked from C++

Status: works on a Boox Note Mini C (Android 16), 2026-12-12.

A test application of its own (package `re.newton.hwrprobe`), not part of
newton: can the MyScript engine a Boox tablet carries be used from native
code, with no Java in the APK?  It binds `com.onyx.android.ksync`'s exported
`KHwrService`, sends each stroke file packed in it and logs the answer.

    python3 tools/android/hwrprobe/build.py -o hwrprobe.apk a.strokes b.strokes
    adb install -r hwrprobe.apk
    adb shell am start -n re.newton.hwrprobe/android.app.NativeActivity
    adb logcat -s hwrprobe
    adb exec-out run-as re.newton.hwrprobe cat files/answers.txt     # name, tab, the JSON
    adb uninstall re.newton.hwrprobe

A stroke file is text, a point a line: `x y milliseconds kind`, in the
tablet's pixels, kind 0 pen down, 1 moved, 2 up.

The service's interface (transaction codes, the protobuf of the strokes, the
answer) is in `hwrprobe.cpp`; it was read with `dexdump` from the tablet's own
`ksync-release.apk`, version 32198.  It is Onyx's private interface and may
change with a firmware update.  Nothing of Onyx's or MyScript's is in this
directory: the service runs in its own process, with its own licence.
