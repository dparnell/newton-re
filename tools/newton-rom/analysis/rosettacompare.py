#!/usr/bin/env python3
"""Set the reconstruction's readings beside the ROM's, word by word.

Usage:
    python rosettacompare.py <host-words.txt> <rom-words.txt> [--all] [--net]

Both files are `W` lines - one per word the Rosetta engine read, as
`W <strokes> "<word>"/<score> ...` - the first written by the host tool
`rosettacalls` (src/recognition/tools/rosettacalls.cpp), the second by
rosettarom.py, from the same record of the engine's calls
(NEWTON_ROSETTA_CALLS).  The two engines were handed exactly the same
strokes, so any difference is the reconstruction's: a word whose first
reading differs is the worst kind, then one whose list of candidates
differs, then one where only the scores do.

Prints each word that differs (every word with --all), with the two
lists, and a count of each kind.  Exits 1 when anything differs.

--net, for files written with --net on both sides, also says where the
two engines first part, stage by stage: the first run of the classifier
(`N` lines) whose geometry, inputs or outputs differ, and the first step
of the search (`S` lines) whose letter scores or column differ - with the
word each is in.  A difference in the search's column with everything
before it the same is a fault in the step that made that column (the
step before the `S` line); `RegisterNewPath` is where to look first.
"""

from __future__ import annotations

import argparse
import re
import sys

CANDIDATE = re.compile(r'"((?:[^"]|"(?=[^ ]*"/))*)"/(\d+)')


def words(path: str):
    out = []
    for line in open(path, encoding="latin-1"):
        if line.startswith("W "):
            strokes = int(line.split()[1])
            out.append((strokes, [(w, int(s)) for w, s in CANDIDATE.findall(line)]))
        elif line.startswith("X "):
            out.append((None, [("<threw: %s>" % line.strip(), 0)]))
    return out


def stages(path: str):
    out = []
    word = 1
    for line in open(path, encoding="latin-1"):
        if line.startswith("W ") or line.startswith("X "):
            word += 1
        elif line.startswith("N ") or line.startswith("S "):
            out.append((word, line.split()))
    return out


def reachable_costs(line, index: int) -> list:
    """The column costs that are this word's at a step at `index`: columns
    0..index.  The `S` line is written before the step shifts the columns
    along (ShiftNetValues), when those are the word's begin column and the
    steps before; anything further out is left from earlier words -
    leftovers on the host, nought in the emulator - and the step never
    reads it as a cost."""
    d = dict(x.split("=", 1) for x in line[4:])
    return d.get("costs", "").split(",")[:index + 1]


def same_step(h, r) -> bool:
    """Two `S` lines the same in everything the search reads."""
    if h[1:4] != r[1:4]:
        return False
    hd = dict(x.split("=", 1) for x in h[4:])
    rd = dict(x.split("=", 1) for x in r[4:])
    if hd.get("segment") != rd.get("segment") or hd["probs"] != rd["probs"] or hd["column"] != rd["column"] \
            or reachable_costs(h, int(h[1])) != reachable_costs(r, int(r[1])):
        return False
    return all(hd["scratch"][j:j + 8] == rd["scratch"][j:j + 8]
               for j in range(0, len(hd["probs"]), 8) if hd["probs"][j:j + 8] != "00000000")


def first_stage_difference(host_path: str, rom_path: str) -> None:
    host, rom = stages(host_path), stages(rom_path)
    for i, ((hw, h), (rw, r)) in enumerate(zip(host, rom)):
        if h == r:
            continue
        if h[0] == r[0] == "S" and same_step(h, r):
            continue
        if h[0] != r[0]:
            print("stage %d: the two did different things (%s in word %d, %s in word %d)" % (i, h[0], hw, r[0], rw))
            return
        if h[0] == "N":
            parts = []
            if h[1] != r[1]:
                parts.append("the strokes (%s, %s)" % (h[1], r[1]))
            if h[2:11] != r[2:11]:
                parts.append("the geometry (host %s, ROM %s)" % (" ".join(h[2:11]), " ".join(r[2:11])))
            for k, name in ((11, "inputs"), (12, "outputs")):
                a, b = h[k].split("=")[1], r[k].split("=")[1]
                n = sum(a[j:j + 2] != b[j:j + 2] for j in range(0, len(a), 2))
                if n:
                    parts.append("%d of the %s" % (n, name))
            print("classifier run %d (word %d) first differs in: %s" % (i, hw, "; ".join(parts)))
        else:
            hd = dict(x.split("=", 1) for x in h[4:])
            rd = dict(x.split("=", 1) for x in r[4:])
            parts = []
            if h[1:4] != r[1:4]:
                parts.append("index/confidence/end (host %s, ROM %s)" % (" ".join(h[1:4]), " ".join(r[1:4])))
            # (`scratch` is only written for the codes CharModifyProbs
            #  keeps, in a buffer allocated without clearing, and the search
            #  reads it only for codes with a probability: the others hold
            #  leftovers on both machines and are not compared)
            live = [j for j in range(0, len(hd["probs"]), 8) if hd["probs"][j:j + 8] != "00000000" or rd["probs"][j:j + 8] != "00000000"]
            n = sum(hd["probs"][j:j + 8] != rd["probs"][j:j + 8] for j in live)
            if n:
                parts.append("%d of the letter probabilities" % n)
            n = sum(hd["scratch"][j:j + 8] != rd["scratch"][j:j + 8] for j in live)
            if n:
                parts.append("%d of the letters' height scores (scratch)" % n)
            if hd["column"] != rd["column"]:
                hc, rc = hd["column"].split(","), rd["column"].split(",")
                k = next((j for j in range(min(len(hc), len(rc))) if hc[j] != rc[j]), min(len(hc), len(rc)))
                parts.append("the column left by the step before, from reading %d (host %s, ROM %s; %d and %d readings)"
                             % (k, ",".join(hc[k:k + 3]), ",".join(rc[k:k + 3]), len(hc), len(rc)))
            if hd.get("segment") != rd.get("segment"):
                parts.append("the candidate segment (host %s, ROM %s; first/count/jump/letters/separation/dot/fragment/joins/box)"
                             % (hd.get("segment"), rd.get("segment")))
            if reachable_costs(h, int(h[1])) != reachable_costs(r, int(r[1])):
                hc, rc = reachable_costs(h, int(h[1])), reachable_costs(r, int(r[1]))
                cols = [j for j in range(min(len(hc), len(rc))) if hc[j] != rc[j]]
                parts.append("the costs of column(s) %s (host %s, ROM %s; cost/alt/jump/letters/word)"
                             % (",".join(map(str, cols)), " ".join(hc[j] for j in cols[:3]), " ".join(rc[j] for j in cols[:3])))
            print("search step %d (word %d, index %s) first differs in: %s" % (i, hw, h[1], "; ".join(parts)))
        return
    if len(host) != len(rom):
        print("the stages agree as far as both go (%d host, %d ROM)" % (len(host), len(rom)))
    else:
        print("every stage agrees")


def show(cands, n=6):
    return " ".join('"%s"/%d' % c for c in cands[:n]) + (" ..." if len(cands) > n else "")


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("host")
    ap.add_argument("rom")
    ap.add_argument("--all", action="store_true", help="show the words that agree as well")
    ap.add_argument("--net", action="store_true", help="say at which stage the two first part (files written with --net)")
    args = ap.parse_args(argv)
    if args.net:
        first_stage_difference(args.host, args.rom)
    host, rom = words(args.host), words(args.rom)
    kinds = {"same": 0, "first reading": 0, "candidates": 0, "scores": 0, "strokes": 0}
    for i in range(max(len(host), len(rom))):
        h = host[i] if i < len(host) else (None, [])
        r = rom[i] if i < len(rom) else (None, [])
        if h == r:
            kind = "same"
        elif h[0] != r[0]:
            kind = "strokes"
        elif not h[1] or not r[1] or h[1][0][0] != r[1][0][0]:
            kind = "first reading"
        elif [w for w, _ in h[1]] != [w for w, _ in r[1]]:
            kind = "candidates"
        else:
            kind = "scores"
        kinds[kind] += 1
        if kind != "same" or args.all:
            print("word %d (%s strokes): %s" % (i + 1, h[0] if h[0] == r[0] else "%s/%s" % (h[0], r[0]),
                                                "same" if kind == "same" else "DIFFERS in " + kind))
            print("    host: " + show(h[1]))
            print("    ROM:  " + show(r[1]))
    print("%d words: %s" % (max(len(host), len(rom)), ", ".join("%d %s" % (v, k) for k, v in kinds.items())))
    return 0 if kinds["same"] == max(len(host), len(rom)) else 1


if __name__ == "__main__":
    sys.exit(main())
