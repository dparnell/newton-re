#!/usr/bin/env python3
"""What newton costs a reMarkable: its processor time, the tablet's, the
battery and the suspends, written down every few seconds while it is used.

    python3 tools/remarkable/powerlog.py start [--host remarkable] [--every 10] [--minutes 120]
    python3 tools/remarkable/powerlog.py report [--host remarkable] [-o FILE]
    python3 tools/remarkable/powerlog.py stop [--host remarkable]

`start` runs a shell loop on the tablet as a systemd unit, newton-powerlog, for
at most --minutes; it writes /tmp/newton-powerlog (memory: gone at a restart)
and changes nothing.  It holds no wake lock: suspended, it stops with the rest,
and goes on afterwards.  `report` fetches the lines (kept in FILE) and gives
the use between them; a core wholly busy is 100%.  `stop` ends it early.
"""
import argparse
import subprocess

THERE = "/tmp/newton-powerlog"
# a line: the clock, seconds since the boot (the suspends counted), newton's
# ticks, the tablet's busy ticks, suspends done, battery %, on the charger,
# wake locks (a tick is 1/100 s)
LOOP = """i=0; while [ $i -lt %d ]; do i=$((i+1)); p=$(pidof newton | cut -d" " -f1); n=0; """ \
       """[ -n "$p" ] && n=$(sed "s/.*) //" /proc/$p/stat | while read a b c d e f g h j k l u s r; do echo $((u+s)); done); """ \
       """b=$(head -n 1 /proc/stat | while read a u n s r; do echo $((u+n+s)); done); """ \
       """echo "$(date +%%T) $(cut -d" " -f1 /proc/uptime) ${p:-0} $n $b $(cat /sys/power/suspend_stats/success) """ \
       """$(cat /sys/class/power_supply/max77818_battery/capacity) $(cat /sys/class/power_supply/max77818-charger/online) """ \
       """$(cat /sys/power/wake_lock | tr " " ,)" >> %s; sleep %d; done"""


def ssh(host, command, **more):
    return subprocess.run(["ssh", "-o", "BatchMode=yes", "-o", "ConnectTimeout=8", host, command], check=True, **more)


def report(text):
    rows = [line.split() for line in text.splitlines() if len(line.split()) >= 8]
    print("%-9s %7s %8s %8s %6s %8s %7s  %s" % ("time", "seconds", "newton", "tablet", "slept", "battery", "charger", "wake locks"))
    for a, b in zip(rows, rows[1:]):
        seconds = float(b[1]) - float(a[1])
        if seconds <= 0:
            continue
        newton = "%.1f%%" % ((int(b[3]) - int(a[3])) / seconds) if a[2] == b[2] != "0" else "-"
        print("%-9s %7.0f %8s %7.1f%% %6s %7s%% %7s  %s" % (b[0], seconds, newton, (int(b[4]) - int(a[4])) / seconds,
              int(b[5]) - int(a[5]) or "", b[6], "yes" if b[7] == "1" else "no", b[8] if len(b) > 8 else "none"))
    same = [(a, b) for a, b in zip(rows, rows[1:]) if a[2] == b[2] != "0"]
    awake = [(a, b) for a, b in same if a[5] == b[5]]
    if awake:
        print("newton while the tablet was awake: %.1f%% of a core on average" % (
            sum(int(b[3]) - int(a[3]) for a, b in awake) / sum(float(b[1]) - float(a[1]) for a, b in awake)))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("step", choices=["start", "report", "stop"])
    parser.add_argument("--host", default="remarkable")
    parser.add_argument("--every", type=int, default=10, help="seconds between the lines")
    parser.add_argument("--minutes", type=int, default=120)
    parser.add_argument("-o", "--out", help="keep the lines here")
    args = parser.parse_args()
    if args.step == "start":
        loop = LOOP % (args.minutes * 60 // args.every, THERE, args.every)
        ssh(args.host, "systemctl stop newton-powerlog 2> /dev/null; rm -f %s; cat > %s.sh; "
            "systemd-run --collect --unit=newton-powerlog /bin/sh %s.sh" % (THERE, THERE, THERE), input=loop.encode())
    elif args.step == "stop":
        ssh(args.host, "systemctl stop newton-powerlog; rm -f %s.sh" % THERE)
    else:
        text = ssh(args.host, "cat " + THERE, stdout=subprocess.PIPE).stdout.decode()
        if args.out:
            with open(args.out, "w") as f:
                f.write(text)
        report(text)


if __name__ == "__main__":
    main()
