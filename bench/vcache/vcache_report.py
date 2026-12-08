#!/usr/bin/env python3
"""T-E6: summarise osk-sim OSK_VCACHE_STATS json files (HOST) into vertex-cost tables.

  python3 bench/vcache/vcache_report.py [--model fifo16] stats1.json [stats2.json ...]

Vertex-cost estimate (label PREDICTED, from the HARDWARE calibration 0.3.0 vertex rows, bench/hardware/
hwcal_20261208_134710.json): 4 draws x 62,500-vertex grid, ordered (~1.0 transform/tri, 500k transforms):
  vs 5 / 24 / 72 / 264 USSE instr -> 5.55 / 5.56 / 11.39 / 38.55 ms; 4-weight skinning (37 instr) 13.36 ms;
  shuffled order (3x the transforms) 15.9 ms  => cost proportional to transformed vertices:
  ns per transform = max(11.1, 2.4 + 0.283 * instr) (+ 14 ns for palette skinning).
This covers vertex-shader execution only, not tiling/parameter-buffer work (hardware: vertex-bound floor > VS sum).
"""
import json, sys, argparse

# primary USSE instruction counts, docs/visual/SHADER_STATS.md (psp2cgc, gxpstat.py); updated by T-E6 below if changed
VS_INSTR = {
    "effect_v": 39, "foliage_pl4_v": 131, "foliage_v": 67, "lit_pl4_v": 96, "lit_skin_pl4_v": 155, "lit_skin_v": 87,
    "grass_v": 44, "lit_v": 37, "litnm_pl2_v": 93, "litnm_skin_pl2_v": 158, "litnm_skin_v": 107, "litnm_spec_v": 69,
    "litnm_v": 51, "lod_v": 37, "lodmsn_v": 38, "sky_v": 20, "skycloud_v": 26, "terrain_v": 39, "treelod_v": 36,
    "water_v": 30,
}
SKIN = {"lit_skin_v", "lit_skin_pl4_v", "litnm_skin_v", "litnm_skin_pl2_v"}


def ns_per_transform(vs, instr=None):
    n = (instr or VS_INSTR).get(vs, 40)
    return max(11.1, 2.4 + 0.283 * n) + (14.0 if vs in SKIN else 0.0)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--model", default="fifo16")
    ap.add_argument("--instr", help="json {vs: instr} overriding VS_INSTR for the 'after' columns")
    ap.add_argument("files", nargs="+")
    a = ap.parse_args()
    instr_after = dict(VS_INSTR)
    if a.instr:
        instr_after.update(json.load(open(a.instr)))
    for f in a.files:
        d = json.load(open(f))
        mi = d["models"].index(a.model)
        oi = {o: i for i, o in enumerate(d["orders"])}
        P = d["per_frame"]
        print(f"\n## {f.split('/')[-1]}  (HOST, {d['frames']} frames, point lights on {d['pl_frames']} frames, model {a.model})")
        al = P.get("all")
        if not al:
            continue
        print(f"all: draws {al['draws']:.0f} tris {al['tris']:.0f} uverts {al['uverts']:.0f} "
              f"transforms cur {al['transforms']['cur'][mi]:.0f} (ACMR {al['transforms']['cur'][mi]/al['tris']:.3f})")
        print("\n| category | draws | tris | verts/tri | ACMR cur | ACMR vc | ACMR weld | ACMR band |")
        print("|---|---:|---:|---:|---:|---:|---:|---:|")
        for k, v in sorted(P.items(), key=lambda kv: -kv[1]["tris"]):
            if not k.startswith("cat:"):
                continue
            t = v["transforms"]
            tr = max(1.0, v["tris"])
            print(f"| {k[4:]} | {v['draws']:.0f} | {v['tris']:.0f} | {v['uverts']/tr:.2f} | {t['cur'][mi]/tr:.3f} | "
                  f"{t['vc'][mi]/tr:.3f} | {t['weld'][mi]/tr:.3f} | {t['band'][mi]/tr:.3f} |")
        # vertex programs: current (frame-wide pl) vs per-draw pl (vs_ideal)
        def vs_ms(prefix, order, instr):
            tot = 0.0
            rows = []
            for k, v in P.items():
                if not k.startswith(prefix):
                    continue
                vs = k[len(prefix):]
                tr_ = v["transforms"][order][mi]
                ms = tr_ * ns_per_transform(vs, instr) * 1e-6
                tot += ms
                rows.append((vs, v["draws"], v["tris"], tr_, ms))
            return tot, sorted(rows, key=lambda r: -r[4])
        base, rows = vs_ms("vs:", "cur", VS_INSTR)
        print(f"\nvertex programs (pre-E6: frame-wide point-light variants, stored index order): PREDICTED VS {base:.2f} ms")
        print("\n| vertex program | USSE instr | draws | tris | share | transforms | PREDICTED VS ms |")
        print("|---|---:|---:|---:|---:|---:|---:|")
        for vs, dr, tr_, tf, ms in rows:
            print(f"| {vs} | {VS_INSTR.get(vs, '?')} | {dr:.0f} | {tr_:.0f} | {100*tr_/al['tris']:.1f}% | {tf:.0f} | {ms:.2f} |")
        pl, rows2 = vs_ms("vs_ideal:", "cur", VS_INSTR)
        print(f"\nE6 per-draw point lights (same index order): PREDICTED VS {pl:.2f} ms ({pl-base:+.2f})")
        print("| vertex program | draws | tris | PREDICTED VS ms |\n|---|---:|---:|---:|")
        for vs, dr, tr_, tf, ms in rows2:
            print(f"| {vs} | {dr:.0f} | {tr_:.0f} | {ms:.2f} |")
        # + terrain band order (gfx) and optional mesh weld (converter)
        def combined(order_mesh, instr):
            tot = 0.0
            for k, v in P.items():
                if not k.startswith("vs_ideal:"):
                    continue
                vs = k[len("vs_ideal:"):]
                order = "band" if vs == "terrain_v" else order_mesh
                tot += v["transforms"][order][mi] * ns_per_transform(vs, instr) * 1e-6
            return tot
        b_cur = combined("cur", VS_INSTR)
        b_weld = combined("weld", VS_INSTR)
        print(f"+ terrain band order: {b_cur:.2f} ms ({b_cur-base:+.2f}); + mesh weld/re-order (converter): {b_weld:.2f} ms "
              f"({b_weld-base:+.2f})")
        if a.instr:
            b_i = combined("cur", instr_after)
            print(f"+ VS instruction changes ({a.instr}): {b_i:.2f} ms ({b_i-base:+.2f})")
        # distance / screen size per category
        for kind in ("px", "dist"):
            cats = sorted({k.split(":")[1] for k in P if k.startswith(kind + ":")})
            bands = sorted({k.split(":")[2] for k in P if k.startswith(kind + ":")},
                           key=lambda b: float(''.join(c for c in b.split('-')[0] if c.isdigit() or c == '.') or 0)
                           * (1000 if 'k' in b.split('-')[0] else 1) if kind == 'dist' else
                           float(b[1:].replace('<', '').split('-')[0].replace('px+', '').replace('px', '')) - (0.5 if '<' in b else 0))
            print(f"\ntriangles by {'projected radius (pixels)' if kind == 'px' else 'distance to the bounding sphere (units)'}:")
            print("| category | " + " | ".join(bands) + " |")
            print("|---|" + "---:|" * len(bands))
            for c in cats:
                print(f"| {c} | " + " | ".join(f"{P.get(f'{kind}:{c}:{b}', {'tris': 0})['tris']:.0f}" for b in bands) + " |")


if __name__ == "__main__":
    main()
