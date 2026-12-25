#!/usr/bin/env python3
"""The ROM's calls against ours, function by function.

Purpose: find reconstruction mistakes of the kind no test happens to reach.
For each reconstructed function (a `// ROM 0x<addr> <mangled>` citation in a
.cpp file, followed by the function's definition), the calls the ROM's
function makes are counted by callee name and compared with the calls our
body makes to the same names. A difference is flagged for review. The
Newton Press -8009 bug (2026-12-15) is the kind it is for: our
CorrectAnyBadStyleRuns called Throw twice, the ROM's once.

How each side is counted:
- The ROM: every BL inside the function's extent (from its symbol to the
  next symbol of any kind), and every B out of the extent to the start of a code
  symbol (a tail call); a target in the patchable jump table is resolved
  to the body it branches to (as callgraph.py does). A callee is known by
  its plain name (`TFoo::Bar(...)` -> `Bar`). Constructors, destructors,
  operators and conversions are left out (ours makes them implicitly), and
  so are the RefVar helpers the ROM calls where our RefVar class works
  inline (--ignore adds more). Indirect calls (virtual calls, calls
  through a pointer) are not seen. An unnamed static function begins at a
  `mov ip, sp` followed by a push: the function before it ends there, and
  a call to one is looked into (two levels deep), as our own helpers are.
- Ours: the definition after the citation (the first `{` in column 0
  within a few lines, up to the `}` in column 0), comments and strings
  removed; every `name(` counts, qualified or not, keywords excepted, and
  the bodies of our own helpers it calls (names the ROM does not have,
  two levels deep) count as part of it. Only names that are some ROM
  function's plain name are compared, so host code is not flagged. Names
  that differ only in spelling are made one (ALIASES: GetFrameSlotRef is
  GetFrameSlot; EXPANDS: OutOfMemory is a Throw; a function of ours named
  otherwise than the ROM function it cites is taken for that one). A
  catch block's `Throw(name, data, destructor)` (the ROM's NextHandler)
  and `RefVar x(...)` (a variable) are not calls.

Kinds of difference that are no mistake, marked or left out:
- ours calls more through `->` or `.`: perhaps virtual, which the ROM
  makes indirectly: not flagged;
- fewer in the ROM, its call just after a place other paths branch to:
  the compiler merged two of ours (tail merging): marked (join);
- more in the ROM, ours in a loop's test: compiled before the loop and
  again at its end: marked (loop);
- more in ours, of a name some class declares virtual: the ROM may call it
  through the vtable: marked (virtual);
- more in ours, of a small function the ROM's compiler writes out in place
  (INLINED: ZeroBytes, SetRect, ...): marked (inline);
- more in ours, in a function that fixes a ROM bug beside the ROM's own
  behaviour (RomBugFixed): marked (fixed).
Others the review meets (docs/work-log.md 2026-12-16): one call of ours
written in each of two branches in the ROM; a helper the ROM inlines or
calls where we do the other; a ROM-only debug path; host code (DEVIATION).
`--show NAME` prints one function's two lists with the ROM's call
addresses, to read beside analysis/romdisasm.py.

The report: functions whose call lists agree at least --near (2 x shared
calls / all calls; default 0.6, 0 for all), closest first - a function
that matches but for one call is the likeliest mistake - and those whose
every difference is marked last.

Inputs:  <build_dir>/rom.bin, symbols.json, layout.json (extract_rom.py,
         dump_symbols.py); the source tree (--src, default src).
Output:  on stdout, the flagged functions:
         `file:line  name  0xaddr  agreement  callee rom/ours [(join|loop|virtual|inline|fixed)], ...`;
         a summary on stderr. --tsv writes one row per differing callee.
Usage:   python tools/newton-rom/analysis/callcheck.py build/MP2x00US [--src src]
             [--area views] [--only-missing] [--show NAME] [--tsv] [--near 0.6]
             [--ignore NAME...]          (about 100 s; --show about 5 s)
"""

from __future__ import annotations

import argparse
import bisect
import collections
import json
import os
import re
import struct
import sys

CITE = re.compile(r"^//\s*ROM\s+(0x[0-9A-Fa-f]+)\s+(\S+)\s*$")
CALL = re.compile(r"([A-Za-z_]\w*)\s*\(")
KEYWORDS = {
    "if", "while", "for", "switch", "return", "sizeof", "catch", "case",
    "defined", "alignof", "decltype", "static_cast", "reinterpret_cast",
    "const_cast", "dynamic_cast", "new", "delete", "throw", "do", "else",
}
# called by the ROM where our RefVar / RefStruct work inline, the C
# compiler's run-time helpers (division, struct copies) and the exception
# macros' machinery (newton_try / newton_catch on the host)
IGNORE = {"AllocateRefHandle", "DisposeRefHandle", "ClearRefHandles",
          "setjmp", "AddExceptionHandler", "ExitHandler", "NextHandler",
          "Subexception", "__pvfn", "FixedMultiply", "FixedDivide",
          "FractMultiply", "FractDivide"}
IGNORE_PREFIX = ("__rt_", "_R", "C$$", "__dl", "__nw", "__vec_")
IGNORE |= {"BinaryData", "ObjectPtr", "free", "malloc"}
# the way into the kernel's monitors, the atomic sections and a task's
# globals: the host's are its own (docs/host-runtime.md)
IGNORE |= {"SendRPCGoo", "SendGoo", "_EnterAtomic", "_ExitAtomic",
           "EnterAtomic", "ExitAtomic", "GetGlobals", "GetHeapSemaphore",
           "RefToAddress", "AddressToRef", "relation"}
# one name on the ROM's side, another (a macro or an inline) on ours
ALIASES = {"GetFrameSlotRef": "GetFrameSlot", "SetArraySlotRef": "SetArraySlot",
           "GetArraySlotRef": "GetArraySlot", "FrameHasSlotRef": "FrameHasSlot",
           "EQRef": "EQ", "SetFrameSlotRef": "SetFrameSlot",
           "DisposePtr": "DisposPtr",
           "OutOfMemory": "Throw",  # (TDocker has one of its own)
           "AllocateArray": "MakeArray", "CString": "GetCString",
           "ArrayRemoveCount": "RemoveArrayElement",
           "memcpy": "BlockMove", "memmove": "BlockMove", "memset": "ZeroBytes"}
# our inline helpers and macros (DDK headers) that are a ROM call
EXPANDS = {"OutOfMemory": "Throw", "THROWIF": "Throw", "THROWNOT": "Throw"}
# small functions the ROM's compiler often wrote out in place (a struct
# cleared or copied, a rectangle set) where ours makes the call, and the
# host's own messages: extra ones of ours are marked (inline)
INLINED = {"ZeroBytes", "BlockMove", "SetRect", "GetPort", "GetCurrentPort",
           "GetCString", "fprintf", "printf", "fflush",
           # a class test (IsInstance, IsString) and a TObjectPtr written out
           "IsSymbol", "IsSubclass", "SymbolName", "LockRef", "UnlockRef",
           "LockRefArg", "UnlockRefArg", "NoFaultObjectPtr",
           # a protocol's class info made by the host's static constructors
           "ClassInfo"}
NEAR = 0.6  # default report: functions whose call lists agree this much
HEADER_LINES = 12  # signature lines allowed between the citation's comment and `{`


def unnamed_starts(rom, size):
    """Where the ROM's functions with a frame begin (`mov ip, sp`, then a push):
    a static function's name is not in the symbol table, so one of these is
    often the only sign that the function before it has ended."""
    words = struct.unpack(">%dI" % (size // 4), rom[:size // 4 * 4])
    return {i * 4 for i in range(len(words) - 1)
            if words[i] == 0xE1A0C00D and words[i + 1] >> 16 == 0xE92D}


def strip_code(text):
    """Comments, string and character literals removed (newlines kept)."""
    out, i, n = [], 0, len(text)
    while i < n:
        c = text[i]
        if text.startswith("//", i):
            j = text.find("\n", i)
            i = n if j < 0 else j
        elif text.startswith("/*", i):
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
            out.append("\n" * text.count("\n", i, j))
            i = j
        elif c in "\"'":
            j = i + 1
            while j < n and text[j] != c:
                j += 2 if text[j] == "\\" else 1
            out.append(c + c)
            i = j + 1
        else:
            out.append(c)
            i += 1
    return "".join(out)


def our_bodies(src, area=None):
    """(file, line, address, mangled, our name, body) for each citation with a body."""
    for root, dirs, files in os.walk(src):
        dirs.sort()
        rel = os.path.relpath(root, src)
        if rel.split(os.sep)[0] in ("ddk",) or (area and not (rel + os.sep).startswith(area.rstrip("/") + os.sep)):
            continue
        for fn in sorted(files):
            if not fn.endswith(".cpp"):
                continue
            path = os.path.join(root, fn)
            with open(path, encoding="utf-8", errors="replace") as f:
                lines = f.read().replace("\r\n", "\n").split("\n")
            for k, line in enumerate(lines):
                m = CITE.match(line)
                if not m:
                    continue
                # the definition: comments, then the signature, then `{` alone
                j, sig = k + 1, 0
                while j < len(lines) and lines[j].startswith("//"):
                    if CITE.match(lines[j]):
                        break  # another citation first: the two share no body we can tell apart
                    j += 1
                if j < len(lines) and CITE.match(lines[j]):
                    continue
                ours = None
                while j < len(lines) and lines[j] != "{" and sig < HEADER_LINES and not lines[j].startswith("//"):
                    n = SIGNATURE.match(lines[j])
                    if n and ours is None:
                        ours = n.group(1).split("::")[-1]
                    j += 1
                    sig += 1
                if j >= len(lines) or lines[j] != "{":
                    continue
                e = j + 1
                while e < len(lines) and lines[e] != "}":
                    e += 1
                if e >= len(lines):
                    continue
                yield path, k + 1, int(m.group(1), 16), m.group(2), ours, "\n".join(lines[j + 1:e])


# a catch block passing the exception on (the ROM's NextHandler, left out)
RETHROW = re.compile(r"\bThrow\s*\(\s*name\s*,\s*data\s*,\s*destructor\s*\)")
LOOP = re.compile(r"\b(for|while)\s*\(")


def loop_tests(code):
    """The spans of loop tests: a for's condition, a while's (also a
    do-while's, harmlessly). The compiler tests a loop before its first
    pass and again at the end of each, so a call there may be two in the ROM."""
    spans = []
    for m in LOOP.finditer(code):
        depth, i, parts = 0, m.end() - 1, [m.end()]
        while i < len(code):
            c = code[i]
            if c == "(":
                depth += 1
            elif c == ")":
                depth -= 1
                if depth == 0:
                    break
            elif c == ";" and depth == 1:
                parts.append(i)
            i += 1
        if m.group(1) == "for" and len(parts) >= 2:
            spans.append((parts[1], parts[2] if len(parts) > 2 else i))
        elif m.group(1) == "while":
            spans.append((m.end(), i))
    return spans


# an inline helper in one of our headers (OSErrIf), its body on the line
# after its name or following
INLINE = re.compile(r"^[ \t]*(?:static\s+)?inline\s+[^;{}()]*?\b(\w+)\s*\([^;{}]*\)[^;{}]*\{", re.M)
# ours alone, for hosts with 64-bit integers: nothing of the ROM's
HOST_FILES = {"NarrowRef.cpp"}


def header_helpers(text):
    """(name, body) of each inline function in a header's text."""
    code = strip_code(text)
    for m in INLINE.finditer(code):
        depth, i = 1, m.end()
        while i < len(code) and depth:
            depth += {"{": 1, "}": -1}.get(code[i], 0)
            i += 1
        yield m.group(1), code[m.end():i - 1]


VIRTUAL = re.compile(r"\bvirtual\b[^;{}()]*?\b(\w+)\s*\(", re.I)


def virtual_names(src):
    """Plain names declared virtual in any header: a call without `->` may
    still be through the vtable (`Dirty(...)` inside a view's method)."""
    names = set()
    for root, _, files in os.walk(src):
        for fn in files:
            if fn.endswith(".h"):
                with open(os.path.join(root, fn), encoding="utf-8", errors="replace", newline="") as f:
                    names.update(VIRTUAL.findall(strip_code(f.read().replace("\r\n", "\n").replace("\r", "\n"))))
    return names


SIGNATURE = re.compile(r"^(?!//|#|\s)(?:[\w:~<>*&,]+\s+)*[*&]*([\w:~]+)\s*\(")


def our_helpers(src):
    """Every function body in column-0 style, by plain name: {name: {file: body}}.
    Used to look inside our own helpers (a `ThrowSoundErr` of ours stands
    for code the ROM had inline)."""
    out = collections.defaultdict(dict)
    for root, dirs, files in os.walk(src):
        if os.path.relpath(root, src).split(os.sep)[0] == "ddk":
            continue
        for fn in files:
            if not fn.endswith((".cpp", ".h")) or fn in HOST_FILES:
                continue
            path = os.path.join(root, fn)
            with open(path, encoding="utf-8", errors="replace") as f:
                text = f.read().replace("\r\n", "\n")
            if fn.endswith(".h"):
                for name, body in header_helpers(text):
                    out[name].setdefault(path, body)
                continue
            lines = text.split("\n")
            for j, line in enumerate(lines):
                if line != "{":
                    continue
                for k in range(j - 1, max(-1, j - 5), -1):
                    m = SIGNATURE.match(lines[k])
                    if m:
                        e = j + 1
                        while e < len(lines) and lines[e] != "}":
                            e += 1
                        out[m.group(1).split("::")[-1]].setdefault(path, "\n".join(lines[j + 1:e]))
                        break
    return out


_expanded = {}
RENAMED = {}  # our name -> the ROM's, where a cited function of ours is named otherwise (ThrowOSErr: _OSErr)


def expand(body, path, rom_names, helpers, depth=2):
    """The body with the bodies of the helpers it calls appended, `depth`
    levels deep: only helpers of ours, never a name the ROM has."""
    if depth == 0:
        return body
    extra = []
    for name in [m.group(1) for m in CALL.finditer(strip_code(body))]:
        if name in rom_names or name in KEYWORDS or name in EXPANDS or name in RENAMED or name not in helpers:
            continue
        bodies = helpers[name]
        where = path if path in bodies else (next(iter(bodies)) if len(bodies) == 1 else None)
        if where is None:
            continue
        key = (where, name, depth)
        if key not in _expanded:
            _expanded[key] = ""  # (a helper calling itself)
            _expanded[key] = expand(bodies[where], where, rom_names, helpers, depth - 1)
        extra.append(_expanded[key])
    return body + "\n" + "\n".join(extra)


def our_calls(body, known):
    """(all calls, member calls, calls in loop tests) by plain name: a
    member call (`a->f(`, `a.f(`) may be virtual, which the ROM makes
    indirectly."""
    calls, member, looped = collections.Counter(), collections.Counter(), collections.Counter()
    code = RETHROW.sub("", strip_code(body))
    spans = loop_tests(code)
    for m in CALL.finditer(code):
        name = m.group(1)
        name = RENAMED.get(name, name)
        name = EXPANDS.get(name, ALIASES.get(name, name))
        before = code[:m.start()].rstrip()
        word = re.search(r"([A-Za-z_]\w*)$", before)
        if word and word.group(1) not in ("return", "else", "case", "do", "throw", "new", "delete"):
            continue  # `RefVar remove(...)`: a variable made, not a call
        if name not in KEYWORDS and name in known:
            calls[name] += 1
            if before.endswith(("->", ".")):
                member[name] += 1
            if any(a <= m.start() < b for a, b in spans):
                looped[name] += 1
    return calls, member, looped


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("build_dir")
    ap.add_argument("--src", default="src")
    ap.add_argument("--area", help="only src/<area> (e.g. views, os600/kernel)")
    ap.add_argument("--only-missing", action="store_true",
                    help="flag only calls the ROM makes more often than we do")
    ap.add_argument("--show", help="print this function's (mangled or plain name) two call lists")
    ap.add_argument("--tsv", action="store_true", help="one row per differing callee")
    ap.add_argument("--ignore", nargs="*", default=[], help="more callee names to leave out")
    ap.add_argument("--near", type=float, default=NEAR,
                    help="report functions whose call lists agree at least this much "
                         "(2 x shared calls / all calls, 0-1; default %(default)s; 0 = all)")
    args = ap.parse_args(argv)

    with open(os.path.join(args.build_dir, "symbols.json")) as f:
        data = json.load(f)
    with open(os.path.join(args.build_dir, "layout.json")) as f:
        rom_size = json.load(f)["rom_size"]
    with open(os.path.join(args.build_dir, "rom.bin"), "rb") as f:
        rom = f.read()
    jt = {v: b for v, b in data["jumptable"]["entries"]}
    ignore = IGNORE | set(args.ignore)

    plain = {}  # address -> plain name, or None for a callee left out
    code = set()
    bounds = {s["address"] for s in data["symbols"] if "jt_index" not in s and s["address"] < rom_size}
    unnamed = unnamed_starts(rom, rom_size) - bounds
    bounds = sorted(bounds | unnamed)
    for s in data["symbols"]:
        if "jt_index" in s or s["class"] != "code" or s["address"] >= rom_size:
            continue
        code.add(s["address"])
        d = s.get("demangled")
        if d:
            name = None if d["kind"] in ("ctor", "dtor", "conversion") or d["name"].startswith("operator") else d["name"]
        else:
            name = s["name"]
        # all capitals: the DDK's macros (MAKEBOOLEAN, RCHAR), out-of-line
        # copies of which the ROM keeps but its callers inline
        if name and (name in IGNORE or name.startswith(IGNORE_PREFIX) or name.isupper()):
            name = None
        plain.setdefault(s["address"], ALIASES.get(name, name))
    starts = sorted(code)
    rom_names = {s["name"] for s in data["symbols"]} | {
        (s.get("demangled") or {}).get("name") for s in data["symbols"]}
    known = {n for n in plain.values() if n} - ignore

    sites = collections.defaultdict(list)  # (function, callee) -> [(call address, after a join)]
    merged_sites = {}

    def rom_calls(addr, depth=2):
        if addr not in code and addr not in unnamed:
            return None
        i = bisect.bisect_right(bounds, addr)
        end = bounds[i] if i < len(bounds) else rom_size
        calls = collections.Counter()
        found, inside = [], set()
        for pc in range(addr, end, 4):
            w = struct.unpack(">I", rom[pc:pc + 4])[0]
            if (w >> 28) == 0xF or (w & 0x0E000000) != 0x0A000000:
                continue
            link = w & 0x01000000
            off = w & 0x00FFFFFF
            if off & 0x800000:
                off -= 0x1000000
            t = (pc + 8 + (off << 2)) & 0xFFFFFFFF
            if not link and addr <= t < end:
                inside.add(t)  # a branch inside the function: a join
                continue
            t = jt.get(t, t)
            if t in unnamed and depth and t != addr:
                # a static function: looked into, as ours is
                inner = rom_calls(t, depth - 1)
                calls.update(inner)
                found.extend((pc, n) for n in inner.elements())
                continue
            if not link and t not in code:
                continue  # not to a function's start
            if t in code and plain.get(t) and plain[t] not in ignore:
                calls[plain[t]] += 1
                found.append((pc, plain[t]))
        merged = collections.Counter()
        for pc, n in found:
            # a call just after a place other paths branch to may stand for
            # several calls of the source (the compiler's tail merging)
            j = any(pc - 4 * k in inside for k in range(0, 5))
            sites[(addr, n)].append((pc, j))
            merged[n] += j
        merged_sites[addr] = merged
        return calls

    helpers = our_helpers(args.src)
    virtual = virtual_names(args.src)
    for _, _, addr, _, ours, _ in our_bodies(args.src):
        if ours and plain.get(addr) and ours != plain[addr] and ours not in rom_names:
            RENAMED[ours] = plain[addr]
    flagged, checked, skipped = [], 0, 0
    for path, line, addr, mangled, ours, body in our_bodies(args.src, args.area):
        if args.show and args.show not in (mangled, plain.get(addr)):
            continue
        body = expand(body, path, rom_names, helpers)
        rc = rom_calls(addr)
        if rc is None:
            skipped += 1
            continue
        checked += 1
        oc, member, looped = our_calls(body, known)
        here = plain.get(addr) or mangled
        if args.show and args.show in (mangled, here):
            print(f"{os.path.relpath(path)}:{line}  {mangled}")
            for n in sorted(set(rc) | set(oc)):
                mark = "" if rc[n] == oc[n] else "   <-- differs"
                at = " ".join(f"0x{pc:08x}" + ("(join)" if j else "") for pc, j in sites[(addr, n)])
                print(f"  {n:40s} rom {rc[n]:3d}  ours {oc[n]:3d}{mark}  {at}")
            continue
        fixes = "RomBugFixed" in body
        diff = []
        for n in sorted(set(rc) | set(oc)):
            if rc[n] == oc[n] or (args.only_missing and rc[n] < oc[n]):
                continue
            if rc[n] < oc[n] and member[n] >= oc[n] - rc[n]:
                continue  # extra member calls: perhaps virtual, unseen in the ROM
            # fewer in the ROM, at a join: perhaps the compiler merged ours
            note = ""
            if rc[n] < oc[n] and merged_sites[addr][n] > 0:
                note = "join"
            elif rc[n] > oc[n] and rc[n] - oc[n] <= looped[n]:
                note = "loop"  # the loop's test, compiled twice
            elif rc[n] < oc[n] and n in virtual:
                note = "virtual"
            elif rc[n] < oc[n] and n in INLINED:
                note = "inline"
            elif rc[n] < oc[n] and fixes:
                note = "fixed"
            diff.append((n, rc[n], oc[n], note))
        if diff:
            shared = sum(min(rc[n], oc[n]) for n in rc)
            near = 2 * shared / max(1, sum(rc.values()) + sum(oc.values()))
            if near >= args.near:
                maybe = all(m for *_, m in diff)
                flagged.append((maybe, near, os.path.relpath(path), line, here, addr, diff))
    if args.show:
        return 0

    # closest first: a function that matches the ROM but for one call is
    # the likeliest mistake; wholly different lists are usually inlining
    # (functions whose every difference may be a merge come last)
    flagged.sort(key=lambda x: (x[0], -x[1], x[2], x[3]))
    for maybe, near, path, line, name, addr, diff in flagged:
        if args.tsv:
            for n, r, o, m in diff:
                print(f"{path}:{line}\t{name}\t0x{addr:08x}\t{near:.2f}\t{n}\t{r}\t{o}\t{m}")
        else:
            print(f"{path}:{line}  {name}  0x{addr:08x}  {near:.2f}  "
                  + ", ".join(f"{n} {r}/{o}" + (f" ({m})" if m else "") for n, r, o, m in diff))
    print(f"{checked} functions compared ({skipped} citations not at a code symbol's start); "
          f"{len(flagged)} reported (agreement >= {args.near}; callee rom/ours)", file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
