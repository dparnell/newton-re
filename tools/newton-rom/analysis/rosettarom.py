#!/usr/bin/env python3
"""Read handwriting with the ROM's own Rosetta engine, in an ARM emulator.

Usage:
    python rosettarom.py <build_dir> <calls.txt> [-o words.txt] [--net] [--fast] [--limit N] [--trace-calls]

<calls.txt> is a record of every call the outside world made into the
Rosetta engine (the printing recogniser), written by the host when
NEWTON_ROSETTA_CALLS=<file> is set (src/recognition/RosettaCalls.h has
the format).  This script plays the same calls through the ROM's code -
RosettaInitialize, RosettaSetArea, RosettaClassify and the rest, at their
ROM addresses - in the Unicorn emulator, and writes the words the ROM's
engine answers in the same `W` lines the host wrote.  Comparing the two
(rosettacompare.py) shows every word the reconstruction reads differently,
which is a fault in the reconstruction (docs/recognition/README.md,
"Rosetta against the ROM").

Inputs: <build_dir>/rom.bin, layout.json and symbols.json (extract_rom.py
and dump_symbols.py); the calls file.  Output: the ROM's `W` lines, one per
word read, to stdout or -o.

The engine needs little of the rest of the OS, and that little is stood in
for here (STUBS below): the memory manager (pointers and handles, from a
plain bump allocator - nothing is ever given back, which a reading of a few
thousand words does not miss), the exception handler list (a throw stops
the run and is reported) and a handful of others.  Everything else is the
ROM's own code.  The ROM is mapped as the machine maps it - at 0, and
uncached at 0x03500000, which the classifier streams its weights through -
with the patchable jump table's slots at 0x01A00000 branching to their
functions, and the initialised RAM (the RW area) copied to 0x0C100800.

--net writes as well an `N` line each time the classifier net is run
(WordRecogNetEvaluate): the strokes, the nine numbers of geometry, the
net's 384 inputs and its 134 outputs - and an `S` line at each step of
the search (SearchProcessSegment, on the way in): the letter scores it is
handed and the newest column as the step before left it (each reading's
score, tail and flags; the columns are at 0x0C101A9C) and every column's
costs - as
`rosettacalls --net` does for the reconstruction - so that rosettacompare.py --net can say at which
stage the two first part: the inputs (the strokes' measuring), the outputs
(the net) or neither (the search above it).

--trace-calls lists, in order of first use, every function the engine
reached through the jump table: the way to find what else needs standing
in for when a new path through the engine is taken.

Needs the `unicorn` Python package (pip install unicorn).
"""

from __future__ import annotations

import argparse
import json
import math
import os
import re
import struct
import sys

try:
    from unicorn import Uc, UcError, UC_ARCH_ARM, UC_MODE_ARM, UC_MODE_BIG_ENDIAN, UC_HOOK_CODE, UC_HOOK_BLOCK, UC_HOOK_MEM_INVALID, UC_HOOK_MEM_READ, UC_HOOK_MEM_READ_AFTER, UC_HOOK_MEM_WRITE
    from unicorn.arm_const import (UC_CPU_ARM_SA1110, UC_ARM_REG_CPSR, UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3,
                                   UC_ARM_REG_SP, UC_ARM_REG_LR, UC_ARM_REG_PC)
except ImportError:  # pragma: no cover
    sys.exit("rosettarom.py needs the unicorn package: pip install unicorn")

ROM_ALIAS = 0x03500000          # the ROM again, uncached
JT_BASE = 0x01000000            # the jump table's virtual slots live in 0x01A00000..
RAM = 0x0C000000                # the machine's RAM, RW data at layout's data_base
HEAP = 0x20000000               # our allocator's
HEAP_SIZE = 0x08000000
STACK_TOP = 0x2FF00000
RETURN = 0x2FFF0000             # where a call made from here returns to
CALLBACK = 0x2FFF0100           # the engine's word callback lands here
MAPPED_TOP = 0x30000000
SEARCH_COLUMNS = 0x0C101A9C     # the search's columns (Search.cpp's gSearchColumns)
SEARCH_COLUMN_COUNT = 0x25      # kSearchColumns

REG_ARGS = (UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3)


class Stop(Exception):
    pass


class RomRosetta:
    def __init__(self, build_dir: str, trace_calls: bool = False, net: bool = False, fast: bool = False):
        self.rom = open(os.path.join(build_dir, "rom.bin"), "rb").read()
        layout = json.load(open(os.path.join(build_dir, "layout.json")))
        aif = layout["aif_header"]
        syms = json.load(open(os.path.join(build_dir, "symbols.json")))

        u = self.u = Uc(UC_ARCH_ARM, UC_MODE_ARM | UC_MODE_BIG_ENDIAN)
        u.ctl_set_cpu_model(UC_CPU_ARM_SA1110)
        u.mem_map(0, 0x01000000)
        u.mem_write(0, self.rom[:0x01000000])
        u.mem_map(ROM_ALIAS, 0x01000000)
        u.mem_write(ROM_ALIAS, self.rom[:0x01000000])
        u.mem_map(JT_BASE, 0x01000000)
        u.mem_map(RAM, 0x00800000)
        ro, rw = aif["ro_area_size"], aif["rw_area_size"]
        u.mem_write(aif["data_base"], self.rom[ro:ro + rw])
        u.mem_map(HEAP, MAPPED_TOP - HEAP)

        # the jump table: each virtual slot a branch to its function
        self.slot_name = {}
        self.addr = {}                  # name -> body address
        self.name_at = {}
        for s in syms["symbols"]:
            if "jt_index" in s:
                self.slot_name[s["address"]] = s["name"]
            elif s.get("class") == "code":
                self.addr.setdefault(s["name"], s["address"])
                self.name_at.setdefault(s["address"], s["name"])
        for virt, target in syms["jumptable"]["entries"]:
            u.mem_write(virt, struct.pack(">I", 0xEA000000 | (((target - virt - 8) >> 2) & 0xFFFFFF)))

        self.heap = HEAP
        self.sizes = {}                 # pointer -> size
        self.words = []                 # the callback's answers, as W lines
        self.stopped = None
        self.calls_seen = []
        self._install_stubs()
        u.hook_add(UC_HOOK_CODE, self._on_callback, begin=CALLBACK, end=CALLBACK)
        u.hook_add(UC_HOOK_MEM_INVALID, self._on_fault)
        # The StrongARM is an ARMv4: an unaligned LDR loads the aligned word
        # and rotates it right by eight times the address's low bits, and
        # the ROM counts on that (WordTailBlockAllocate reads the search's
        # free list, a halfword at 0x0C104FB4, with `ldr r3, [r5, #0xa]`).
        # Unicorn loads the four bytes at the address whatever CPU it is
        # told it is, and cannot be made to fault.
        #
        # By default every read is watched: the rotated word is put in memory
        # just before an unaligned load and the bytes there put back just
        # after it, and an unaligned STR (which on an ARMv4 writes the
        # aligned word) stops the run.  This is exact, and costs most of the
        # run's time.
        #
        # --fast watches only the instructions that can do it: every
        # `LDR Rd, [Rn, #imm]` in the ROM whose offset is not a multiple of
        # four (the compiler's way of reaching a halfword through a word
        # load).  When one is about to run with an unaligned address, it is
        # done here, rotation and all, and stepped over.  A word load from a
        # misaligned *base* register is not caught this way, so --fast is
        # only for a quick look: a comparison that matters is run exact.
        self._unaligned = None
        self.unaligned_loads = 0
        if not fast:
            u.hook_add(UC_HOOK_MEM_READ, self._on_read)
            u.hook_add(UC_HOOK_MEM_READ_AFTER, self._on_read_after)
            u.hook_add(UC_HOOK_MEM_WRITE, self._on_write)
        else:
            self._install_unaligned_loads(aif["ro_area_size"])
        self.fpa = [0.0] * 8
        if net:
            self._install_net_probe()
        if trace_calls:
            seen = set()

            def on_block(uc, address, size, _):
                name = self.slot_name.get(address)
                if name and name not in seen:
                    seen.add(name)
                    self.calls_seen.append(name)
            u.hook_add(UC_HOOK_BLOCK, on_block, begin=0x01A00000, end=0x01C00000)

    # -- the classifier probe (--net) ------------------------------------
    def _install_net_probe(self) -> None:
        entry = self.addr["WordRecogNetEvaluate"]
        evaluate = {self.addr["BPNetEvaluate"]} | {a for a, n in self.slot_name.items() if n == "BPNetEvaluate"}
        after = None
        for a in range(entry, entry + 0x400, 4):          # the call to BPNetEvaluate in it
            w = self.r32(a)
            if (w >> 24) == 0xEB:
                off = w & 0xFFFFFF
                if off & 0x800000:
                    off -= 1 << 24
                if a + 8 + (off << 2) in evaluate:
                    after = a + 4
                    break
        if after is None:
            raise Stop("no call to BPNetEvaluate in WordRecogNetEvaluate")
        state = {}

        def on_entry(uc, address, size, _):
            state["net"] = self.arg(1)
            state["strokes"] = struct.unpack(">h", uc.mem_read(self.arg(2), 2))[0]
            state["geometry"] = [self.arg(i) for i in range(3, 12)]

        def on_after(uc, address, size, _):
            net = state["net"]
            units, outputs = self.r32(net + 0x3C), self.r32(net + 0x40)
            n_in, n_out = struct.unpack(">hh", uc.mem_read(net + 0x44, 4))
            geometry = " ".join(str(v - (1 << 32) if v & 0x80000000 else v) for v in state["geometry"])
            self.words.append("N %d %s in=%s out=%s" % (state["strokes"], geometry,
                                                       bytes(uc.mem_read(units, n_in)).hex(),
                                                       bytes(uc.mem_read(outputs, n_out)).hex()))
        self.u.hook_add(UC_HOOK_CODE, on_entry, begin=entry, end=entry)
        self.u.hook_add(UC_HOOK_CODE, on_after, begin=after, end=after)

        def on_step(uc, address, size, _):
            probs, scratch, index = self.arg(1), self.arg(2), self.arg(3)
            confidence, ends = self.arg(5), self.arg(6) & 0xFF
            columns = self.r32(SEARCH_COLUMNS)
            nodes = []
            if columns:
                column = self.r32(columns)
                count = uc.mem_read(column + 0x78, 1)[0]
                for i in range(count):
                    node = self.r32(column + 4 * i)
                    score, tail = struct.unpack(">hH", uc.mem_read(node + 8, 4))
                    nodes.append("%d/%04x/%x" % (score, tail, self.r32(node + 4)))
            costs = []
            if columns:
                for i in range(SEARCH_COLUMN_COUNT):
                    c = self.r32(columns + 4 * i)
                    jump, real = struct.unpack(">BB", uc.mem_read(c + 0x79, 2))
                    cost, alt, words = struct.unpack(">iiI", uc.mem_read(c + 0x88, 12))
                    word = str(struct.unpack(">i", uc.mem_read(words + 4, 4))[0]) if words else "-"
                    costs.append("%d/%d/%d/%d/%s" % (cost, alt, jump, real, word))
            signed = confidence - (1 << 32) if confidence & 0x80000000 else confidence
            seg = self.arg(4)
            first, count, f04, real = struct.unpack(">hhhh", uc.mem_read(seg, 8))
            box = struct.unpack(">iiii", uc.mem_read(seg + 0x0C, 16))
            dot, = struct.unpack(">B", uc.mem_read(seg + 0x1C, 1))
            frag, joins = struct.unpack(">BB", uc.mem_read(seg + 0x24, 2))
            sep, = struct.unpack(">i", uc.mem_read(seg + 0x28, 4))
            segment = "%d/%d/%d/%d/%d/%d/%d/%d/%d/%d/%d/%d" % (first, count, f04, real, sep, dot, frag, joins,
                                                              box[0], box[1], box[2], box[3])
            self.words.append("S %d %d %d segment=%s probs=%s scratch=%s column=%s costs=%s" % (
                index, signed, ends, segment, bytes(uc.mem_read(probs, 1024)).hex(),
                bytes(uc.mem_read(scratch, 1024)).hex(), ",".join(nodes), ",".join(costs)))
        step = self.addr["SearchProcessSegment"]
        self.u.hook_add(UC_HOOK_CODE, on_step, begin=step, end=step)

    # -- memory ---------------------------------------------------------
    def alloc(self, n: int, clear: bool = True) -> int:
        p = (self.heap + 15) & ~15
        self.heap = p + max(n, 4) + 16
        if self.heap > STACK_TOP - 0x100000:
            raise Stop("out of heap")
        if clear:
            self.u.mem_write(p, bytes(max(n, 4)))
        self.sizes[p] = n
        return p

    def new_handle(self, data: bytes) -> int:
        p = self.alloc(len(data))
        self.u.mem_write(p, data)
        h = self.alloc(4)
        self.w32(h, p)
        return h

    def w32(self, a: int, *v: int) -> None:
        self.u.mem_write(a, struct.pack(">%dI" % len(v), *[x & 0xFFFFFFFF for x in v]))

    def r32(self, a: int) -> int:
        return struct.unpack(">I", self.u.mem_read(a, 4))[0]

    def arg(self, i: int) -> int:
        if i < 4:
            return self.u.reg_read(REG_ARGS[i])
        return self.r32(self.u.reg_read(UC_ARM_REG_SP) + 4 * (i - 4))

    def ret(self, v: int = 0) -> None:
        self.u.reg_write(UC_ARM_REG_R0, v & 0xFFFFFFFF)

    # -- the OS, stood in for -------------------------------------------
    def _install_stubs(self) -> None:
        def new_ptr():
            self.ret(self.alloc(self.arg(0)))

        def new_handle():
            n = self.arg(0)
            p = self.alloc(n)
            h = self.alloc(4)
            self.w32(h, p)
            self.ret(h)

        def ptr_size():
            self.ret(self.sizes.get(self.arg(0), 0))

        def handle_size():
            h = self.arg(0)
            self.ret(self.sizes.get(self.r32(h), 0) if h else 0)

        def set_ptr_size():
            p, n = self.arg(0), self.arg(1)
            old = self.sizes.get(p, 0)
            if n > old:
                raise Stop("SetPtrSize grows a block in place (%#x, %d -> %d)" % (p, old, n))
            self.sizes[p] = n
            self.ret(0)

        def realloc_ptr():
            p, n = self.arg(0), self.arg(1)
            q = self.alloc(n)
            old = self.sizes.get(p, 0)
            if p and old:
                self.u.mem_write(q, bytes(self.u.mem_read(p, min(old, n))))
            self.ret(q)

        def set_handle_size():
            h, n = self.arg(0), self.arg(1)
            p = self.r32(h)
            old = self.sizes.get(p, 0)
            q = self.alloc(n)
            if p and old:
                self.u.mem_write(q, bytes(self.u.mem_read(p, min(old, n))))
            self.w32(h, q)
            self.ret(0)

        def zero():
            self.ret(0)

        def throw():
            raise Stop("the engine threw: %#x (from %#x)" % (self.arg(0), self.u.reg_read(UC_ARM_REG_LR)))

        stubs = {
            "NewPtr": new_ptr, "NewPtrClear": new_ptr, "NewNamedPtr": new_ptr, "NewNamedPtrClear": new_ptr,
            "NewWiredPtr": new_ptr, "NewPtrClear__FUl": new_ptr, "malloc": new_ptr, "calloc": None,
            "DisposPtr": zero, "DisposePtr": zero, "free": zero, "SetPtrName": zero,
            "GetPtrSize": ptr_size, "SetPtrSize": set_ptr_size, "ReallocPtr": realloc_ptr,
            "NewHandle": new_handle, "NewHandleClear": new_handle, "NewNamedHandle": new_handle,
            "DisposHandle": zero, "DisposeHandle": zero, "GetHandleSize": handle_size,
            "SetHandleSize": set_handle_size, "HLock": lambda: self.ret(self.r32(self.arg(0)) if self.arg(0) else 0), "HUnlock": zero, "MoveHHi": zero,
            "IsFakeHandle": zero, "MemError": zero,
            "AddExceptionHandler": zero, "RemoveExceptionHandler": zero, "ExitHandler": zero,
            "log": lambda: self._float_result(math.log(self._double_args())),
            "Throw": throw, "ThrowErr": throw, "Rethrow": throw, "ThrowMsg": throw,
        }
        stubs["calloc"] = lambda: self.ret(self.alloc(self.arg(0) * self.arg(1)))
        self.stubbed = {}
        for name, fn in stubs.items():
            a = self.addr.get(name)
            if a is None:
                continue
            self.stubbed[a] = (name, fn)
            self.u.hook_add(UC_HOOK_CODE, self._on_stub, begin=a, end=a)

    _COND = {
        0x0: lambda n, z, c, v: z, 0x1: lambda n, z, c, v: not z,
        0x2: lambda n, z, c, v: c, 0x3: lambda n, z, c, v: not c,
        0x4: lambda n, z, c, v: n, 0x5: lambda n, z, c, v: not n,
        0x6: lambda n, z, c, v: v, 0x7: lambda n, z, c, v: not v,
        0x8: lambda n, z, c, v: c and not z, 0x9: lambda n, z, c, v: not c or z,
        0xA: lambda n, z, c, v: n == v, 0xB: lambda n, z, c, v: n != v,
        0xC: lambda n, z, c, v: not z and n == v, 0xD: lambda n, z, c, v: z or n != v,
        0xE: lambda n, z, c, v: True,
    }

    def _install_unaligned_loads(self, ro_size: int) -> None:
        rom = self.rom
        regs = [UC_ARM_REG_R0 + i for i in range(13)] + [UC_ARM_REG_SP, UC_ARM_REG_LR, UC_ARM_REG_PC]

        def on_load(uc, address, size, _):
            w = self.r32(address)
            cpsr = uc.reg_read(UC_ARM_REG_CPSR)
            n, z, c, v = (cpsr >> 31) & 1, (cpsr >> 30) & 1, (cpsr >> 29) & 1, (cpsr >> 28) & 1
            if not self._COND[w >> 28](n, z, c, v):
                return
            rn, rd = (w >> 16) & 0xF, (w >> 12) & 0xF
            base = address + 8 if rn == 15 else uc.reg_read(regs[rn])
            off = (w & 0xFFF) * (1 if (w >> 23) & 1 else -1)
            pre = (w >> 24) & 1
            at = (base + off if pre else base) & 0xFFFFFFFF
            if not at & 3:
                return
            word = self.r32(at & ~3)
            k = 8 * (at & 3)
            uc.reg_write(regs[rd], ((word >> k) | (word << (32 - k))) & 0xFFFFFFFF)
            if (not pre or (w >> 21) & 1) and rn != rd:
                uc.reg_write(regs[rn], (base + off) & 0xFFFFFFFF)
            self.unaligned_loads += 1
            if rd != 15:
                uc.reg_write(UC_ARM_REG_PC, address + 4)

        for a in range(0, ro_size, 4):
            w = struct.unpack(">I", rom[a:a + 4])[0]
            # LDR (word, immediate offset) with an offset not a multiple of four
            if ((w >> 26) & 3) == 1 and not (w >> 25) & 1 and not (w >> 22) & 1 \
                    and (w >> 20) & 1 and (w & 0xFFF) & 3 and (w >> 28) != 0xF:
                self.u.hook_add(UC_HOOK_CODE, on_load, begin=a, end=a)

    def _on_read(self, uc, access, address, size, value, _):
        if size != 4 or not address & 3:
            return
        aligned = address & ~3
        word = struct.unpack(">I", uc.mem_read(aligned, 4))[0]
        n = 8 * (address & 3)
        rotated = ((word >> n) | (word << (32 - n))) & 0xFFFFFFFF
        self._unaligned = (address, bytes(uc.mem_read(address, 4)))
        uc.mem_write(address, struct.pack(">I", rotated))
        self.unaligned_loads += 1

    def _on_read_after(self, uc, access, address, size, value, _):
        if self._unaligned is not None and self._unaligned[0] == address:
            uc.mem_write(address, self._unaligned[1])
            self._unaligned = None

    def _on_write(self, uc, access, address, size, value, _):
        if size == 4 and address & 3:
            pc = uc.reg_read(UC_ARM_REG_PC)
            self.stopped = "an unaligned STR at %#x (pc %#x %s), not emulated" % (address, pc, self.where(pc))
            uc.emu_stop()

    # -- floating point -------------------------------------------------
    # The StrongARM has no floating point: the ROM's few FPA instructions
    # trapped to its float emulator, and Unicorn knows nothing of them
    # either.  The engine's only ones are in SegmentSetWordSpacing (FLT,
    # LDF, MUF, STF, FIX) around a call to `log`, which is done in Python
    # (its argument in r0:r1, its answer in f0, as APCS-FPA has it).
    def _double_args(self) -> float:
        return struct.unpack(">d", struct.pack(">II", self.arg(0), self.arg(1)))[0]

    def _float_result(self, v: float) -> None:
        self.fpa[0] = v

    def _on_fpa(self, uc) -> bool:
        pc = uc.reg_read(UC_ARM_REG_PC)
        w = self.r32(pc)
        cp = (w >> 8) & 0xF
        if (w >> 28) != 0xE or cp not in (1, 2):
            self.stopped = "undefined instruction %08x at %#x %s" % (w, pc, self.where(pc))
            return False
        regs = [UC_ARM_REG_R0 + i for i in range(13)] + [UC_ARM_REG_SP, UC_ARM_REG_LR]
        f = self.fpa
        if (w >> 24) & 0xF == 0xE and w & 0x10:             # CPRT: FLT, FIX
            op, rd = (w >> 20) & 0xF, (w >> 12) & 0xF
            if op == 0:                                     # FLT Fn, Rd
                v = uc.reg_read(regs[rd])
                f[(w >> 16) & 7] = float(v - (1 << 32) if v & 0x80000000 else v)
            elif op == 1:                                   # FIX Rd, Fm (rounding in bits 6-5)
                x = f[w & 7]
                mode = (w >> 5) & 3
                n = {0: round(x), 1: math.ceil(x), 2: math.floor(x), 3: math.trunc(x)}[mode]
                uc.reg_write(regs[rd], int(n) & 0xFFFFFFFF)
            else:
                self.stopped = "FPA register transfer %08x at %#x not emulated" % (w, pc)
                return False
        elif (w >> 24) & 0xF == 0xE:                        # CPDO
            op, fn, fd = (w >> 20) & 0xF, (w >> 16) & 7, (w >> 12) & 7
            fm = float((0, 1, 2, 3, 4, 5, 0.5, 10)[w & 7]) if w & 8 else f[w & 7]
            ops = {0: lambda a, b: a + b, 1: lambda a, b: a * b, 2: lambda a, b: a - b,
                   3: lambda a, b: b - a, 4: lambda a, b: a / b, 5: lambda a, b: b / a}
            if w & 0x8000:                                  # monadic: MVF and friends
                if op != 0:
                    self.stopped = "FPA monadic %08x at %#x not emulated" % (w, pc)
                    return False
                f[fd] = fm
            elif op in ops:
                f[fd] = ops[op](f[fn], fm)
            else:
                self.stopped = "FPA operation %08x at %#x not emulated" % (w, pc)
                return False
        elif (w >> 25) & 7 == 6 and cp == 1:                # LDF / STF
            p_, up, wb, load = (w >> 24) & 1, (w >> 23) & 1, (w >> 21) & 1, (w >> 20) & 1
            rn, fd = (w >> 16) & 0xF, (w >> 12) & 7
            prec = ((w >> 21) & 2) | ((w >> 15) & 1)        # X:Y - 0 single, 1 double
            if prec not in (0, 1):
                self.stopped = "FPA extended transfer %08x at %#x not emulated" % (w, pc)
                return False
            base = pc + 8 if rn == 15 else uc.reg_read(regs[rn])
            off = (w & 0xFF) * 4 * (1 if up else -1)
            addr = base + off if p_ else base
            fmt = ">d" if prec == 1 else ">f"
            if load:
                f[fd] = struct.unpack(fmt, bytes(uc.mem_read(addr, struct.calcsize(fmt))))[0]
            else:
                uc.mem_write(addr, struct.pack(fmt, f[fd]))
            if wb or not p_:
                uc.reg_write(regs[rn], (base + off) & 0xFFFFFFFF)
        else:
            self.stopped = "FPA instruction %08x at %#x not emulated" % (w, pc)
            return False
        uc.reg_write(UC_ARM_REG_PC, pc + 4)
        return True

    def _on_stub(self, uc, address, size, _):
        name, fn = self.stubbed[address]
        try:
            fn()
        except Stop as e:
            self.stopped = str(e)
            uc.emu_stop()
            return
        uc.reg_write(UC_ARM_REG_PC, uc.reg_read(UC_ARM_REG_LR))

    def _on_callback(self, uc, address, size, _):
        words, scores, strokes, count = (self.arg(i) for i in range(4))
        line = "W %d" % strokes
        for i in range(count):
            w = self.r32(words + 4 * i)
            text = bytes(uc.mem_read(w, 64)).split(b"\0")[0].decode("latin-1")
            score = struct.unpack(">H", uc.mem_read(scores + 2 * i, 2))[0]
            line += ' "%s"/%d' % (text, score)
        self.words.append(line)
        uc.reg_write(UC_ARM_REG_PC, uc.reg_read(UC_ARM_REG_LR))

    def _on_fault(self, uc, access, address, size, value, _):
        pc = uc.reg_read(UC_ARM_REG_PC)
        self.stopped = "memory fault at %#x (pc %#x %s, lr %#x)" % (address, pc, self.where(pc), uc.reg_read(UC_ARM_REG_LR))
        return False

    def where(self, pc: int) -> str:
        best = max((a for a in self.name_at if a <= pc), default=None)
        return "%s+%#x" % (self.name_at[best], pc - best) if best is not None else "?"

    # -- calling into the ROM -------------------------------------------
    def call(self, name: str, *args: int, limit: int = 2_000_000_000) -> int:
        u = self.u
        sp = STACK_TOP
        extra = args[4:]
        sp -= 4 * len(extra)
        for i, v in enumerate(extra):
            self.w32(sp + 4 * i, v)
        for r, v in zip(REG_ARGS, args):
            u.reg_write(r, v & 0xFFFFFFFF)
        u.reg_write(UC_ARM_REG_SP, sp)
        u.reg_write(UC_ARM_REG_LR, RETURN)
        self.stopped = None
        start = self.addr[name]
        while True:
            try:
                u.emu_start(start, RETURN, count=limit)
                break
            except UcError as e:
                # (an FPA instruction stops the emulator: it is done here
                #  and the run goes on from the next one)
                pc = u.reg_read(UC_ARM_REG_PC)
                if not self.stopped and self._on_fpa(u):
                    start = pc + 4
                    continue
                raise Stop("%s: %s at pc %#x %s" % (name, self.stopped or e, pc, self.where(pc)))
        if self.stopped:
            raise Stop("%s: %s" % (name, self.stopped))
        if u.reg_read(UC_ARM_REG_PC) != RETURN:
            raise Stop("%s: did not return within %d instructions (pc %#x %s)" % (name, limit, u.reg_read(UC_ARM_REG_PC), self.where(u.reg_read(UC_ARM_REG_PC))))
        return u.reg_read(UC_ARM_REG_R0)

    # -- the calls file ---------------------------------------------------
    def area(self, fields: dict) -> int:
        a = self.alloc(0x68)
        u = self.u
        u.mem_write(a, struct.pack(">BB", int(fields["f00"]), int(fields["f01"])))
        self.w32(a + 8, int(fields["flags"]))
        sym = fields["symbols"]
        self.w32(a + 0x0C, *[int(sym[i:i + 8], 16) for i in range(0, 64, 8)])
        u.mem_write(a + 0x2C, struct.pack(">5h", *(int(fields[k]) for k in ("base", "boxleft", "boxright", "boxtop", "boxbottom"))))
        m = [int(x) for x in fields["map"].split(",")]
        u.mem_write(a + 0x4C, struct.pack(">10h", *m))
        u.mem_write(a + 0x60, struct.pack(">6B", *(int(fields[k]) for k in ("label", "dictcount", "smallheight", "xspace", "yspace", "letterspace"))))

        def dict_handle(text):
            return 0 if text == "-" else self.new_handle(bytes.fromhex(text))
        self.w32(a + 4, dict_handle(fields["main"]))
        self.w32(a + 0x38, *[dict_handle(fields["d%d" % i]) for i in range(5)])
        return a

    def play(self, path: str, limit: int, log=None) -> None:
        for n, line in enumerate(open(path, encoding="latin-1")):
            parts = line.split()
            if not parts:
                continue
            op = parts[0]
            try:
                if op == "I":
                    self.call("InitROMDictionaryData__Fv", limit=limit)
                    self.call("RosettaInitialize", int(parts[1]), int(parts[2]), CALLBACK, limit=limit)
                elif op == "K":
                    self.call("RosettaAwaken", limit=limit)
                elif op == "V":
                    self.call("RosettaInitializeValues", limit=limit)
                elif op == "D":
                    self.call("RosettaDontClassify", int(parts[1]), limit=limit)
                elif op == "A":
                    fields = dict(p.split("=", 1) for p in parts[1:])
                    self.call("RosettaSetArea", self.area(fields), limit=limit)
                elif op == "C":
                    count, start, end = int(parts[1]), int(parts[2]), int(parts[3])
                    points = 0
                    if count:
                        xy = [int(v) for v in parts[4:4 + 2 * count]]
                        points = self.alloc(8 * count)
                        self.w32(points, *xy)
                    self.call("RosettaClassify", count, points, start, end, limit=limit)
                elif op == "G":
                    self.call("RosettaGetBaseLine", self.alloc(8), limit=limit)
                elif op == "S":
                    self.call("RosettaSleep", limit=limit)
            except Stop as e:
                raise Stop("line %d (%s): %s" % (n + 1, op, e))
            if log:
                while self.words:
                    log.write(self.words.pop(0) + "\n")
                    log.flush()


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("build_dir")
    ap.add_argument("calls")
    ap.add_argument("-o", "--output", help="the W lines to this file (default stdout)")
    ap.add_argument("--net", action="store_true", help="write an N line each time the classifier net is run")
    ap.add_argument("--fast", action="store_true", help="watch only the loads that can be unaligned, not every read (a quick look only: can miss a misaligned base register)")
    ap.add_argument("--limit", type=int, default=2_000_000_000, help="instructions allowed for one call")
    ap.add_argument("--trace-calls", action="store_true", help="list the functions reached through the jump table")
    args = ap.parse_args(argv)
    r = RomRosetta(args.build_dir, trace_calls=args.trace_calls, net=args.net, fast=args.fast)
    out = open(args.output, "w", encoding="latin-1") if args.output else sys.stdout
    status = 0
    try:
        r.play(args.calls, args.limit, out)
    except Stop as e:
        print("rosettarom: stopped: %s" % e, file=sys.stderr)
        status = 1
    if args.trace_calls:
        print("rosettarom: reached through the jump table: " + " ".join(r.calls_seen), file=sys.stderr)
    return status


if __name__ == "__main__":
    sys.exit(main())
