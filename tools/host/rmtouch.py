#!/usr/bin/env python3
"""Decode a reMarkable's raw Marker and touch input and say which touches
the palm rejection lets through as the pen (docs/host-remarkable.md,
"Palm rejection"; src/host/remarkable/PalmGuard.h).

Capture on the tablet, while writing with the hand resting on the glass
(reading the devices beside xochitl and newton changes nothing):

    ssh remarkable 'cat /dev/input/event2 > /tmp/ev2.bin & A=$!; \\
        cat /dev/input/event3 > /tmp/ev3.bin & B=$!; sleep 180; kill $A $B'
    scp remarkable:/tmp/ev2.bin remarkable:/tmp/ev3.bin <dir>/

(event2 is the Marker, event3 the touch screen on the Paper Pro Move and the
Paper Pro: /proc/bus/input/devices names them.)  Then:

    python3 tools/host/rmtouch.py <dir>/ev2.bin <dir>/ev3.bin [--palm-major 21] [--holdoff 800]

Inputs: the two captures, raw `struct input_event`s of a 64-bit tablet
(24 bytes, little-endian).  Output, on stdout: the Marker's spans in range,
then one line per touch contact - its start (seconds into the capture and
UTC), length, the sizes (ABS_MT_TOUCH_MAJOR) it reported in order, its tool
types, how long since the Marker last touched and last was in range, and
whether the old rule (the Marker's last contact at least the hold-off ago,
no other finger down) and the new one (PalmGuard's: the Marker out of range
for the hold-off, no palm-sized or palm-tool contact on the glass or lifted
within it, no other finger down) take it for the pen.  The new rule is
judged with the size the contact had reported by its start plus 50 ms
(AppLoad's touch reaches newton by way of xochitl, after the device's).
Nothing is written.
"""

import argparse
import bisect
import datetime
import struct

EV_SYN, EV_KEY, EV_ABS = 0, 1, 3
BTN_TOOL_PEN, BTN_TOOL_RUBBER, BTN_TOUCH = 0x140, 0x141, 0x14A
ABS_MT_SLOT, ABS_MT_TOUCH_MAJOR, ABS_MT_TOOL_TYPE, ABS_MT_TRACKING_ID = 0x2F, 0x30, 0x37, 0x39
MT_TOOL_PALM = 2


def read_events(path):
    data = open(path, "rb").read()
    out = []
    for i in range(0, len(data) - 23, 24):
        sec, usec, kind, code, value = struct.unpack("<qqHHi", data[i:i + 24])
        out.append((sec + usec / 1e6, kind, code, value))
    return out


def marker_spans(pen):
    """The Marker's spans in range, and the times of its events while touching."""
    spans, start, near = [], None, {BTN_TOOL_PEN: False, BTN_TOOL_RUBBER: False}
    touching, contact_times = False, []
    for t, kind, code, value in pen:
        if kind == EV_KEY and code in near:
            was = any(near.values())
            near[code] = value != 0
            now = any(near.values())
            if now and not was:
                start = t
            elif was and not now and start is not None:
                spans.append((start, t))
                start = None
        elif kind == EV_KEY and code == BTN_TOUCH:
            touching = value != 0
            contact_times.append(t)
        elif kind == EV_SYN and touching:
            contact_times.append(t)
    if start is not None:
        spans.append((start, pen[-1][0]))
    return spans, contact_times


def contacts(touch):
    """The touch device's contacts (multitouch protocol B)."""
    slot, live, done = 0, {}, []
    for t, kind, code, value in touch:
        if kind != EV_ABS:
            continue
        if code == ABS_MT_SLOT:
            slot = value
        elif code == ABS_MT_TRACKING_ID:
            if value >= 0:
                live[slot] = {"start": t, "id": value, "majors": [], "tools": []}
            elif slot in live:
                c = live.pop(slot)
                c["end"] = t
                done.append(c)
        elif slot in live and code == ABS_MT_TOUCH_MAJOR:
            live[slot]["majors"].append((t, value))
        elif slot in live and code == ABS_MT_TOOL_TYPE:
            live[slot]["tools"].append((t, value))
    return sorted(done, key=lambda c: c["start"])


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("marker", help="the Marker's raw events (event2)")
    parser.add_argument("touch", help="the touch screen's raw events (event3)")
    parser.add_argument("--palm-major", type=int, default=21, help="the size that is a palm (PalmGuard's fPalmMajor)")
    parser.add_argument("--holdoff", type=int, default=800, help="the hold-off, ms (NEWTON_RM_TOUCH_HOLDOFF)")
    args = parser.parse_args()
    holdoff = args.holdoff / 1000.0

    pen = read_events(args.marker)
    touch = read_events(args.touch)
    t0 = min(pen[0][0] if pen else 1e18, touch[0][0] if touch else 1e18)
    spans, contact_times = marker_spans(pen)
    found = contacts(touch)

    def is_palm(c, by):
        return any(v >= args.palm_major for t, v in c["majors"] if t <= by) \
            or any(v == MT_TOOL_PALM for t, v in c["tools"] if t <= by)

    def since_contact(t):
        i = bisect.bisect_left(contact_times, t)
        return t - contact_times[i - 1] if i > 0 else float("inf")

    def since_range(t):
        if any(a <= t <= b for a, b in spans):
            return 0.0
        ends = [t - b for a, b in spans if b < t]
        return min(ends) if ends else float("inf")

    print(f"the Marker in range {len(spans)} times:",
          ", ".join(f"{a - t0:.1f}-{b - t0:.1f}" for a, b in spans))
    print("  start  (UTC)            length  sizes                     tools  contact  range   old  new")
    old_count = new_count = 0
    for c in found:
        start = c["start"]
        other = any(o is not c and o["start"] < start < o["end"] for o in found)
        palm_near = any(o is not c and o["start"] <= start + 0.05 and o["end"] > start - holdoff and is_palm(o, start + 0.05)
                        for o in found)
        sc, sr = since_contact(start), since_range(start)
        old = not other and sc >= holdoff
        new = not other and sr >= holdoff and not is_palm(c, start + 0.05) and not palm_near
        old_count += old
        new_count += new
        when = datetime.datetime.fromtimestamp(start, datetime.timezone.utc).strftime("%H:%M:%S.%f")[:-3]
        sizes = ",".join(str(v) for t, v in c["majors"]) or "-"
        tools = ",".join(str(v) for t, v in c["tools"]) or "-"
        print(f"{start - t0:7.2f}  {when}  {c['end'] - start:5.2f}s  {sizes:24.24}  {tools:5}  {sc:7.2f}  {sr:6.2f}  "
              f"{'pen' if old else '-':4} {'pen' if new else '-'}")
    print(f"{len(found)} contacts: the old rule took {old_count} for the pen, the new {new_count}")


if __name__ == "__main__":
    main()
