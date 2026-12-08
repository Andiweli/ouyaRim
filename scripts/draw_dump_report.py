#!/usr/bin/env python3
"""T-D1: summarise one HOST mock-submit draw list (osk-sim with OSK_MOCK_DRAW_DUMP=<csv>).

    OSK_MOCK_DRAW_DUMP=draws.csv build/host/engine/app/osk-sim --data ~/OpenSK-Vita-data/ \
        --pose 14931 -48534 895 62 -5 12 0x81A --frames 240
    scripts/draw_dump_report.py draws.csv

Prints draws/tris by kind (refs, LOD blocks, terrain), small-draw counts, state/texture changes in submit order, and
an upper bound on what merging refs per (cell, pass, program, state, textures) could remove. Label: HOST (counts only,
no timing).
"""
import csv
import sys
from collections import Counter, defaultdict

CELL = 4096.0


def main(path):
    rows = list(csv.DictReader(open(path)))
    if not rows:
        sys.exit("empty dump")
    n = len(rows)
    tris = sum(int(r["tris"]) for r in rows)
    print(f"HOST draw dump {path}: {n} draws, {tris} tris")
    groups = defaultdict(list)
    for r in rows:
        kind = "terrain" if r["kind"] == "2" else ("lod_block" if r["lod_block"] != "0" else "ref")
        groups[kind].append(r)
    for kind, rs in sorted(groups.items()):
        t = sum(int(r["tris"]) for r in rs)
        lv = Counter(r["mesh_lod"] for r in rs)
        print(f"  {kind:9s} draws {len(rs):5d} tris {t:7d}  mesh-LOD levels {dict(sorted(lv.items()))}")
    for lim in (16, 64, 256):
        small = [r for r in rows if int(r["tris"]) <= lim]
        print(f"  draws <= {lim:3d} tris: {len(small):5d} ({100.0 * len(small) / n:.0f}%), "
              f"{sum(int(r['tris']) for r in small)} tris")
    ch = Counter()
    prev = None
    for r in rows:
        key = (r["prog"], r["state"], r["tex0"], r["tex1"], r["mat"])
        if prev:
            for name, i in (("program", 0), ("state", 1), ("texture", 2), ("material", 4)):
                if name == "texture":
                    if (key[2], key[3]) != (prev[2], prev[3]):
                        ch[name] += 1
                elif key[i] != prev[i]:
                    ch[name] += 1
        prev = key
    print("  changes in submit order: " + ", ".join(f"{k} {v}" for k, v in ch.items()))
    refs = groups.get("ref", [])
    buckets = Counter((int(float(r["x"]) // CELL), int(float(r["y"]) // CELL), r["pass"], r["prog"], r["state"],
                       r["tex0"], r["tex1"]) for r in refs)
    print(f"  ref merge bound (cell+pass+program+state+textures): {len(refs)} -> {len(buckets)} draws "
          f"(-{len(refs) - len(buckets)}); ignores per-ref transforms, so it needs pre-transformed batches")


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    main(sys.argv[1])
