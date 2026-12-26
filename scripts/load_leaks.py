#!/usr/bin/env python3
"""What a load leaves behind: the static variables of osk-sim that differ between two dumps (script step "statics FILE").

  scripts/load_leaks.py SIM FRESH DIRTY [SAME]

FRESH: the save loaded into a new process. DIRTY: the same save loaded after playing. SAME (optional): FRESH once more; what
differs between those two is chance and is left out. Pointers into the program are compared without their slide.
"""
import struct, subprocess, sys


def read(path):
    d, out, at = open(path, "rb").read(), [], 0
    while at < len(d):
        addr, n, slide = struct.unpack_from("<QQQ", d, at)
        out.append((addr, d[at + 24:at + 24 + n], slide))
        at += 24 + n
    return out


def words(img):
    m = {}
    for addr, d, slide in img:
        for i in range(0, len(d) - 7, 4):
            m[addr + i] = d[i:i + 4]
    return m


def is_heap(img, addr):
    for a, d, _ in img:
        if a <= addr < a + len(d) - 7:
            for o in (addr, addr - 4):
                if o >= a and (o - a) % 8 == 0:
                    v = struct.unpack_from("<Q", d, o - a)[0]
                    if 0x100000000 <= v < 0x800000000000:
                        return True
    return False


def main():
    sim, *files = sys.argv[1:]
    img = [read(f) for f in files]
    w = [words(i) for i in img]
    sym = []
    for l in subprocess.run(["nm", "-n", sim], capture_output=True, text=True).stdout.splitlines():
        p = l.split()
        if len(p) == 3 and p[1] in "sSdDbBcC":
            sym.append((int(p[0], 16), p[2].lstrip("_")))
    diffs = [a for a in w[0] if w[0][a] != w[1].get(a) and (len(w) < 3 or w[0][a] == w[2].get(a))]
    sym.append((0x7e0000000000, "OskQuestSys"))
    k, by = 0, {}
    for a in sorted(diffs):
        while k + 1 < len(sym) and sym[k + 1][0] <= a:
            k += 1
        if not is_heap(img[0], a) and not is_heap(img[1], a):
            by.setdefault(sym[k], []).append(a)
    for (base, name), al in by.items():
        show = []
        for a in al[:12]:
            x, y = w[0][a], w[1][a]
            show.append(f"+{a - base:x}:{struct.unpack('<I', x)[0]:x}/{struct.unpack('<I', y)[0]:x}")
        print(f"{name} ({len(al)}): {' '.join(show)}")


if __name__ == "__main__":
    main()
