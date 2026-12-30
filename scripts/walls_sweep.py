#!/usr/bin/env python3
"""Stands the player before every word wall of the game: does he learn the next of its shout's words (one more each time).

  scripts/walls_sweep.py --exe build/host/tests/world_sweep [--data DIR] [--save FILE] [--out DIR] [--only REF,..] [--all]
"""
import argparse, os, struct, subprocess, sys, tempfile, zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from things_sweep import ESM, fields


def props(v):
    """{script: {property: value}} of a VMAD; objects as their form."""
    out, o = {}, 6
    _, fmt, n = struct.unpack_from("<HHH", v)

    def text():
        nonlocal o
        k, = struct.unpack_from("<H", v, o); o += 2 + k
        return v[o - k:o].decode("latin1")

    def one(t):
        nonlocal o
        if t == 1:
            f = struct.unpack_from("<I", v, o + (4 if fmt == 2 else 0))[0]; o += 8
            return f
        if t == 2: return text()
        if t in (3, 4): o += 4; return struct.unpack_from("<i" if t == 3 else "<f", v, o - 4)[0]
        if t == 5: o += 1; return bool(v[o - 1])
        k, = struct.unpack_from("<I", v, o); o += 4
        return [one(t - 10) for _ in range(k)]
    for _ in range(n):
        name = text(); o += 1
        k, = struct.unpack_from("<H", v, o); o += 2
        p = out.setdefault(name.lower(), {})
        for _ in range(k):
            key = text(); t = v[o]; o += 2
            p[key.lower()] = one(t)
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--exe", default="build/host/tests/world_sweep")
    ap.add_argument("--data", default=str(Path.home() / "OpenSK-Vita-data"))
    ap.add_argument("--esm", default=str(ESM))
    ap.add_argument("--save", default="")
    ap.add_argument("--out", default="")
    ap.add_argument("--only", default="")
    ap.add_argument("--all", action="store_true")
    a = ap.parse_args()
    out = Path(a.out or tempfile.mkdtemp(prefix="walls_"))
    out.mkdir(parents=True, exist_ok=True)
    d = open(a.esm, "rb").read()
    at, walls, words, cells = {}, [], {}, {}

    def walk(o, e, world, cell):
        while o < e:
            t, n = d[o:o + 4], struct.unpack_from("<I", d, o + 4)[0]
            if t == b"GRUP":
                lab, kind = struct.unpack_from("<Ii", d, o + 8)
                if kind or d[o + 8:o + 12] in (b"CELL", b"WRLD", b"WOOP"):
                    walk(o + 24, o + n, lab if kind == 1 else world, lab if kind in (6, 8, 9, 10) else cell)
                o += n
                continue
            if t in (b"REFR", b"CELL", b"WOOP"):
                fl, form = struct.unpack_from("<II", d, o + 8)
                b = d[o + 24:o + 24 + n]
                fs = dict(fields(zlib.decompress(b[4:]) if fl & 0x40000 else b))
                if t == b"WOOP": words[form] = fs[b"EDID"][:-1].decode()
                elif t == b"CELL": cells[form] = fs.get(b"EDID", b"?\0")[:-1].decode()
                elif b"DATA" in fs:
                    at[form] = (world, cell, struct.unpack_from("<6f", fs[b"DATA"]))
                    if b"VMAD" in fs and b"ordWallTrigger" in fs[b"VMAD"]:
                        all_ = {}
                        for name, p in props(fs[b"VMAD"]).items():
                            if "wordwalltrigger" in name: all_.update(p)
                        walls.append((form, all_))
            o += 24 + n
    walk(24 + struct.unpack_from("<I", d, 4)[0], len(d), 0, 0)
    only = {int(x, 16) for x in a.only.split(",") if x}
    todo = {}
    for form, p in walls:
        world, cell, pos = at[form]
        if cells.get(cell, "").startswith(("Warehouse", "Smoke", "QA", "Test", "E3")) or (only and form not in only): continue
        look = [x for k in (1, 2, 3) for x in at.get(p.get(f"looktargetword0{k}", 0), at[form])[2][:3]]
        todo[form] = ([p.get(f"myword0{k}", 0) for k in (1, 2, 3)], world, cell, look, pos)
    lst = out / "walls.txt"
    lst.write_text("".join(f"{f:08X} {w[0]:08X} {w[1]:08X} {w[2]:08X} {'W' if wo else 'I'} {wo or c:08X} {' '.join(f'{x:.0f}' for x in l)} {p[0]:.0f} {p[1]:.0f} {p[2]:.0f}\n" for f, (w, wo, c, l, p) in todo.items()))
    places = out / "places.txt"
    places.write_text("I 000133C6 -255 -380 8 0 RiverwoodSleepingGiantInn\n")
    cmd = [a.exe, "--data", a.data.rstrip("/") + "/", "--places", str(places)] + (["--save", a.save] if a.save else [])
    with open(out / "log.txt", "w") as log:
        subprocess.run(cmd, stdout=log, stderr=subprocess.STDOUT, env=dict(os.environ, OSK_SWEEP_WALLS=str(lst)))
    n = bad = 0
    for line in open(out / "log.txt", errors="replace"):
        if not line.startswith("WALL\t"): continue
        _, form, before, after, secs, near, note = line.rstrip("\n").split("\t")
        w, world, cell, _, _ = todo[int(form, 16)]
        n += 1
        fine = sum(x != y for x, y in zip(before, after)) == 1
        if fine and not a.all: continue
        bad += not fine
        print(f"{form} {'/'.join(words.get(x, '-') for x in w)} in {cells.get(cell, '?') or hex(cell)}: {'fine' if fine else 'not one word learnt'} | {before} -> {after} after {secs} s, {near} from it, {note}")
    print(f"{bad} to look at of {n} (asked for {len(todo)}); log in {out}")


if __name__ == "__main__":
    main()
