#!/usr/bin/env python3
"""Symbolise a PS Vita crash dump (ux0:data/psp2core-*.psp2dmp) against the engine ELF that was running.

    scripts/vita_core.py DUMP.psp2dmp ELF [--module osk] [--addr2line PATH]

Prints the crashed thread (stop reason, registers), the faulting PC/LR as file:line, registers that point into the
module's data (as symbols), and probable return addresses found on the crashed thread's stack.

The engine ELF is linked at 0x81000000 but the loader places the module elsewhere (HARDWARE run 4: text at
0x81009000, data at 0x81100000), so addresses are rebased with the module segments from the dump's MODULE_INFO note.
Use the ELF of the exact build that ran: scripts/vita_auto.sh keeps one per deployed build in build/vita_deployed/.
"""
import argparse
import gzip
import os
import re
import struct
import subprocess
import sys

STOP_REASONS = {0: "none", 0x30002: "undefined instruction", 0x30003: "prefetch abort", 0x30004: "data abort",
                0x60080: "division by zero"}
SDK = os.environ.get("VITASDK", os.path.expanduser("~/vitasdk"))


def u32(b, o):
    return struct.unpack_from("<I", b, o)[0]


def load_core(path):
    raw = open(path, "rb").read()
    if raw[:2] == b"\x1f\x8b":
        raw = gzip.decompress(raw)
    if raw[:4] != b"\x7fELF":
        sys.exit("not an ELF core: %s" % path)
    phoff, phnum = u32(raw, 28), struct.unpack_from("<H", raw, 44)[0]
    notes, loads = {}, []
    for i in range(phnum):
        t, off, va, _pa, fsz, _msz, _fl, _al = struct.unpack_from("<8I", raw, phoff + 32 * i)
        if t == 4:
            nsz, dsz, _typ = struct.unpack_from("<3I", raw, off)
            name = raw[off + 12:off + 12 + nsz].rstrip(b"\0").decode("ascii", "replace")
            notes[name] = raw[off + 12 + ((nsz + 3) & ~3):][:dsz]
        elif t == 1:
            loads.append((va, raw[off:off + fsz]))
    return notes, loads


def read_mem(loads, addr, n):
    for va, data in loads:
        if va <= addr and addr + n <= va + len(data):
            return data[addr - va:addr - va + n]
    return None


def module_segments(minfo, name):
    """(text_base, text_size, data_base, data_size) of the named module from the MODULE_INFO note."""
    for m in re.finditer(re.escape(name.encode()) + b"\0", minfo):
        o = m.start()
        if o > 0 and minfo[o - 1] != 0:  # must be the start of the name field
            continue
        segs = []
        for p in range(o + 16, min(o + 0xa0, len(minfo) - 16), 4):
            attr, base, size = u32(minfo, p), u32(minfo, p + 4), u32(minfo, p + 8)
            if attr in (5, 6) and 0x80000000 <= base < 0xa0000000 and 0 < size < 0x10000000:
                if not segs or base != segs[-1][0]:
                    segs.append((base, size))
            if len(segs) == 2:
                return segs[0][0], segs[0][1], segs[1][0], segs[1][1]
    return None


def threads(tinfo, rinfo):
    out = {}
    n = u32(tinfo, 4)
    o = 8
    for _ in range(n):
        size = u32(tinfo, o)
        uid = u32(tinfo, o + 4)
        name = tinfo[o + 8:o + 40].split(b"\0")[0].decode("ascii", "replace")
        out[uid] = {"name": name, "stop": u32(tinfo, o + 0x74), "pc": u32(tinfo, o + 0x9c),
                    "stack": (u32(tinfo, o + 0x38), u32(tinfo, o + 0x3c))}
        o += size
    n = u32(rinfo, 4)
    o = 8
    for _ in range(n):
        size = u32(rinfo, o)
        uid = u32(rinfo, o + 4)
        if uid in out:
            out[uid]["regs"] = [u32(rinfo, o + 8 + 4 * r) for r in range(16)]
        o += size
    return out


def elf_info(elf, tool):
    rd = subprocess.run([tool + "readelf", "-lW", elf], capture_output=True, text=True).stdout
    loads = [l.split() for l in rd.splitlines() if l.strip().startswith("LOAD")]
    text_va, data_va = int(loads[0][2], 16), int(loads[1][2], 16)
    syms = []
    for l in subprocess.run([tool + "nm", "-n", elf], capture_output=True, text=True).stdout.splitlines():
        p = l.split()
        if len(p) == 3:
            syms.append((int(p[0], 16), p[2]))
    return text_va, data_va, syms


def short(path):
    m = re.search(r"(engine|tools|shared|tests|third_party)/.*", path)
    return m.group(0) if m else path


def sym_for(syms, a):
    best = None
    for va, name in syms:
        if va > a:
            break
        best = (va, name)
    return "%s+0x%x" % (best[1], a - best[0]) if best else "?"


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("dump")
    ap.add_argument("elf")
    ap.add_argument("--module", default="osk")
    ap.add_argument("--stack-words", type=int, default=512)
    ap.add_argument("--all", action="store_true", help="also print every other thread (watchdog dumps: where the "
                    "main thread was stuck)")
    a = ap.parse_args()
    tool = os.path.join(SDK, "bin", "arm-vita-eabi-")
    notes, loads = load_core(a.dump)
    seg = module_segments(notes.get("MODULE_INFO", b""), a.module)
    if not seg:
        sys.exit("module %r not found in MODULE_INFO" % a.module)
    tb, ts, db, ds = seg
    text_va, data_va, syms = elf_info(a.elf, tool)
    to_elf = lambda x: x - tb + text_va if tb <= x < tb + ts else (x - db + data_va if db <= x < db + ds else None)
    print("module %s: text 0x%08x+0x%x, data 0x%08x+0x%x (ELF text 0x%08x, data 0x%08x)" % (a.module, tb, ts, db, ds,
                                                                                       text_va, data_va))
    th = threads(notes["THREAD_INFO"], notes["THREAD_REG_INFO"])
    crashed = [(u, t) for u, t in th.items() if t["stop"]]
    if not crashed and not a.all:
        print("no thread has a stop reason; threads: " + ", ".join(t["name"] for t in th.values()))
        return 1
    order = crashed + ([(u, t) for u, t in th.items() if not t["stop"]] if a.all else [])
    for uid, t in order:
        r = t.get("regs", [0] * 16)
        if t["stop"]:
            print("\ncrashed thread 0x%x %s: %s (0x%x)" % (uid, t["name"], STOP_REASONS.get(t["stop"], "?"), t["stop"]))
        else:
            print("\nthread 0x%x %s (not stopped)" % (uid, t["name"]))
        print("  " + "  ".join("r%d=%08x" % (i, r[i]) for i in range(13)))
        print("  sp=%08x lr=%08x pc=%08x" % (r[13], r[14], r[15]))
        addrs = []
        for label, v in (("pc", r[15]), ("lr", r[14])):
            e = to_elf(v & ~1)
            if e is not None and tb <= v < tb + ts:
                addrs.append((label, e))
        for label, e in addrs:
            loc = subprocess.run([tool + "addr2line", "-f", "-i", "-C", "-e", a.elf, hex(e)], capture_output=True,
                                 text=True).stdout.strip().split("\n")
            print("  %s -> 0x%08x  %s" % (label, e, "  ".join(short(x) for x in loc)))
        for i in range(13):
            e = to_elf(r[i])
            if e is not None and db <= r[i] < db + ds:
                print("  r%d -> data %s" % (i, sym_for(syms, e)))
        sp = r[13]
        mem = read_mem(loads, sp, a.stack_words * 4) or b""
        if not mem:
            for va, data in loads:
                if va <= sp < va + len(data):
                    mem = data[sp - va:]
                    break
        print("  probable return addresses on the stack:")
        seen = 0
        for o in range(0, len(mem) - 3, 4):
            v = u32(mem, o)
            if v & 1 and tb <= v < tb + ts:
                e = to_elf(v & ~1) - 2
                loc = subprocess.run([tool + "addr2line", "-f", "-C", "-e", a.elf, hex(e)], capture_output=True,
                                     text=True).stdout.split("\n")
                print("    sp+0x%03x  0x%08x  %s  %s" % (o, e, loc[0], short(loc[1]) if len(loc) > 1 else ""))
                seen += 1
                if seen >= 24:
                    break
    return 0


if __name__ == "__main__":
    sys.exit(main())
