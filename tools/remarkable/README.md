# tools/remarkable

newton on a reMarkable tablet - the Paper Pro first.  The whole story (the
tablet, AppLoad's qtfb, the build, the device steps) is
`docs/host-remarkable.md`; this is the list of tools.

| tool | what it does | run |
|---|---|---|
| `openssl-arm64.sh` | an aarch64 OpenSSL 3 (Ubuntu's arm64 packages, unpacked into `tmp/openssl-arm64`) to link the tablet's newton against the tablet's own `libssl.so.3`/`libcrypto.so.3`: TLS for ipps:// and Mail (`docs/host-remarkable.md`, "TLS on the tablet") | `tools/remarkable/openssl-arm64.sh`, then the `-DOPENSSL_*` options it prints on the cross build's cmake |
| `rmprobe.c`, `build_probe.py` | a probe of the tablet: system, glibc, display and input devices, AppLoad; `--events S`, `--qtfb S` | `python tools/remarkable/build_probe.py -o tmp/rmpp-app`, then `scp tmp/rmpp-app/rmprobe root@10.11.99.1:/home/root/newton/` and `ssh root@10.11.99.1 /home/root/newton/rmprobe` |
| `qtfbserver.py` | a stand-in for AppLoad's qtfb server (Linux only), with scripted steps and PNG snapshots | `python3 tools/remarkable/qtfbserver.py --socket /tmp/newton-qtfb.sock --step quiet:6 --step snap:x.png -- ./qemu-aarch64-static -L sysroot ./newton ...` |
| `epdtest.py`, `epdtest.c` | a trial of the Move's panel through its own screen library, xochitl stopped for it and brought back: strips to write in, each in other waveforms | `python3 tools/remarkable/epdtest.py build -o build/epdtest --zig <zig>`, then `install`, `run`, `log` |
| `epaperstub.py`, `epaperstub.c` | a stand-in for that library and the Move's input devices, to run newton's own panel driver on this computer (Linux only) | `python3 tools/remarkable/epaperstub.py --newton build/rmhost/host/newton -- --objects build/rmhost/romsrc-objects.bin --display 318x564 --scale 3` |
| `powerlog.py` | newton's processor use, the battery and the suspends on the tablet, written down while it is used | `python3 tools/remarkable/powerlog.py start` ... `report` |
| `package.py` | an AppLoad application directory for newton (`--old-appload`: for an AppLoad before v0.6.0) | `python tools/remarkable/package.py --newton <newton> --objects <romsrc-objects.bin> -o tmp/rmpp-app/newton` |
| `icon.py` | the launcher's icon: a MessagePad with handwriting and a stylus, 150 x 150 grays (what AppLoad shows), anti-aliased; `package.py` uses it | `python tools/remarkable/icon.py -o icon.png [--size 150]` |
| `snap.ns` | the headless check: Setup's screen as `native-welcome.pgm` | see its header |
| `rmthreads.sh` | each thread of a running process: its CPU time and context switches per second over a window, busiest first (BusyBox only) - what keeps the tablet awake | `scp tools/remarkable/rmthreads.sh root@10.11.99.1:/tmp/`, then `ssh root@10.11.99.1 'sh /tmp/rmthreads.sh $(pidof newton) 20'` |
| `rmsample.c` (built by `build_probe.py`) | the sampling profiler's trigger: sends newton's sample signal (SIGRTMIN+3) to each running thread every interval; newton appends the stacks to its sample file | `rmsample <pid> [seconds] [interval-us]` - below |

## Profiling on the tablet

The tablet has no `perf`, `gdb` or Python, so newton samples itself
(`src/host/newton.cpp`, `HostInstallSampler`) and `rmsample` only sends
the signal.  What is needed and how:

1. **A build with symbols**: the Release cross build is stripped (`-s`), so
   make a RelWithDebInfo one (`docs/host-remarkable.md`, "The build", with
   `-DCMAKE_BUILD_TYPE=RelWithDebInfo`; 38 MB).
2. **The sampler**: `python tools/remarkable/build_probe.py -o tmp/rmpp-tools`
   (`tmp/rmpp-tools/rmsample`).
3. **On the tablet**, with both copied to a directory of ours
   (`/home/root/newton-perf` here) and the object file beside newton:

        rm -f /tmp/newton-sample-*.txt
        ./newton --objects romsrc-objects.bin --display 320x480 --erase --store rb.store --headless 300 --script rbmany.ns &
        sleep 15; ./rmsample $(pidof newton) 20 2000  # 20 s, a round every 2 ms
        kill $(pidof newton)

   (`rbmany.ns` being `redrawbench.ns` with `rbRounds` raised), which leaves
   `/tmp/newton-sample-<pid>.txt` (some 7000 samples).
4. **Named on the development machine**, under WSL for `c++filt`:

        python3 tools/host/linuxsample.py --samples samples.txt --exe <the build's newton> --save tmp/rm-walk.json --top 40 [--callees NAME] [--callers NAME]

   prints the functions by self and inclusive time
   (`tools/host/stackreport.py`, as `profile.py --walk` prints them), and
   `--save` keeps the stacks for `profile.py --load` (or `linuxsample.py
   --load`) to be asked again.

Found with it (2026-10-03, branch `perf/drawing`): the tablet's profile of
a redraw has the same shape as the desktop's - the Cortex-A53 is about
twenty times slower than the development machine at everything, not at
anything in particular - except the display driver's conversion to grays,
18% of a redraw there against 11%.
