#!/usr/bin/env python3
"""GPU attribution table from the E5 matrix mode (docs/perf/E5_GPU_MATRIX.md).

    scripts/gpu_matrix_report.py DIR_OR_CSV [-o report.md]

Reads gpu_matrix.csv (and gpu_matrix_meta.json next to it, if present) copied from ux0:data/opensk/ and prints a
markdown report: per pose, every variant's GPU time (median of the per-pass medians), delta and % of the baseline,
plus derived splits (fixed floor, fragment vs vertex, fill share from the half-resolution viewport, per-feature cost
= baseline - feature off). The label column (HARDWARE / EMULATOR / ...) is carried through: EMULATOR numbers are
correctness checks only and must not be quoted as Vita performance.
"""
import csv
import json
import os
import statistics
import sys

GPU = "gpu_us_median"
SCENE = "scene_us_median"


def load(path):
    csv_path = os.path.join(path, "gpu_matrix.csv") if os.path.isdir(path) else path
    with open(csv_path, newline="") as f:
        rows = list(csv.DictReader(f))
    meta_path = os.path.join(os.path.dirname(csv_path), "gpu_matrix_meta.json")
    meta = None
    if os.path.exists(meta_path):
        try:
            with open(meta_path) as f:
                meta = json.load(f)
        except (OSError, ValueError):
            meta = None
    return rows, meta


def ms(us):
    return us / 1000.0


def agg(rows, pose, variant, col=GPU):
    vals = [float(r[col]) for r in rows if r["pose"] == pose and r["variant"] == variant and int(r["samples"]) > 0]
    return statistics.median(vals) if vals else None


def spread(rows, pose, variant, col=GPU):
    vals = [float(r[col]) for r in rows if r["pose"] == pose and r["variant"] == variant and int(r["samples"]) > 0]
    return (max(vals) - min(vals)) if len(vals) > 1 else 0.0


def first(rows, pose, variant, col):
    for r in rows:
        if r["pose"] == pose and r["variant"] == variant:
            return r[col]
    return ""


def fmt(v, nd=2):
    return "-" if v is None else f"{v:.{nd}f}"


def report(rows, meta):
    out = []
    labels = sorted({r["label"] for r in rows})
    builds = sorted({r.get("build", "") for r in rows})
    out.append("# GPU attribution matrix\n")
    out.append(f"Label: **{', '.join(labels)}**; build {', '.join(b for b in builds if b) or '?'}; "
               f"{len(rows)} rows.")
    if "HARDWARE" not in labels:
        out.append("\n> Not a HARDWARE run: GPU times below are emulator/host artefacts, use them only to check that "
                   "every variant ran (draw/triangle counts, probe values).")
    if meta:
        out.append(f"\nSamples per row {meta.get('samples')}, warm-up {meta.get('warmup')} frames, passes "
                   f"{meta.get('passes')}, run time {meta.get('duration_s')} s.")
    out.append("\nGPU time = sampled frame, sceGxmEndScene -> fragment done, median per row, then median over passes "
               "(`clean` timing: vblank 0, display queue drained, GPU idle at scene start). Scene = sceGxmBeginScene -> "
               "done (includes vertex work overlapped with CPU submission). Spread = max - min over passes.\n")
    poses = []
    for r in rows:
        if r["pose"] not in poses:
            poses.append(r["pose"])
    variants = []
    for r in rows:
        if r["variant"] not in variants:
            variants.append(r["variant"])
    summary = []
    for pose in poses:
        base = agg(rows, pose, "baseline")
        out.append(f"\n## {pose}\n")
        if meta:
            for p in meta.get("poses", []):
                if p.get("name") == pose:
                    a = p.get("audit", {})
                    out.append(f"Pose {p.get('pos')} yaw {p.get('yaw')} pitch {p.get('pitch')} hour {p.get('hour')}, "
                               f"settled at frame {p.get('settle_frame')}. GPU memory: CDRAM {a.get('cdram_used_kb')}/"
                               f"{a.get('cdram_kb')} KB, main {a.get('main_used_kb')}/{a.get('main_kb')} KB; textures "
                               f"{a.get('textures')} (no mips {a.get('tex_no_mips')}, in main {a.get('tex_in_main')}), "
                               f"meshes in main {a.get('mesh_in_main')}.\n")
        out.append("| variant | GPU ms | spread | Δ vs baseline ms | % of baseline | scene ms | submit ms | draws | tris "
                   "| prog | tex | skipped | depth probe |")
        out.append("|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|")
        for v in variants:
            g = agg(rows, pose, v)
            if g is None:
                continue
            d = (g - base) if base is not None else None
            pct = (100.0 * g / base) if base else None
            out.append(f"| {v} | {fmt(ms(g))} | {fmt(ms(spread(rows, pose, v)))} | "
                       f"{fmt(ms(d)) if d is not None else '-'} | {fmt(pct, 0)} | "
                       f"{fmt(ms(agg(rows, pose, v, SCENE) or 0))} | {fmt(agg(rows, pose, v, 'cpu_submit_ms_mean'))} | "
                       f"{first(rows, pose, v, 'draws')} | {first(rows, pose, v, 'tris')} | "
                       f"{first(rows, pose, v, 'program_changes')} | {first(rows, pose, v, 'texture_changes')} | "
                       f"{first(rows, pose, v, 'dbg_skipped')} | {first(rows, pose, v, 'depth_probe_words')} |")
        if base is None:
            continue

        def get(v):
            return agg(rows, pose, v)

        lines = []
        clear, flat, half, flat_half = get("clear_only"), get("flat_frag"), get("half_res_viewport"), get("flat_half_res")
        if clear is not None:
            lines.append(f"fixed floor (scene + clear + overlay, no world): {ms(clear):.2f} ms "
                         f"({100 * clear / base:.0f}%)")
        if flat is not None:
            lines.append(f"fragment shading (baseline - flat_frag): {ms(base - flat):.2f} ms "
                         f"({100 * (base - flat) / base:.0f}%); vertex + raster + HSR floor {ms(flat):.2f} ms")
        if half is not None:
            fill = (base - half) * 4.0 / 3.0  # T = V + F, T_half = V + F/4
            lines.append(f"pixel-proportional work from the 1/4-area viewport: {ms(fill):.2f} ms "
                         f"({100 * fill / base:.0f}%), rest {ms(base - fill):.2f} ms")
        if flat_half is not None and clear is not None:
            lines.append(f"vertex-bound floor (flat_half_res - clear_only): {ms(flat_half - clear):.2f} ms")
        for v, what in (("terrain_off", "terrain"), ("statics_off", "full-detail statics"), ("actors_off", "actors"),
                        ("lod_off", "object LOD"), ("treelod_off", "tree LOD cards"), ("grass_off", "grass"),
                        ("water_off", "water"), ("sky_off", "sky + clouds"), ("blended_off", "blended (effects)"),
                        ("discard_off", "all alpha-tested draws"), ("no_discard", "discard instruction (vs opaque)"),
                        ("unlit_frag", "lighting/fog/grade in lit fragment programs"),
                        ("no_normalmap", "normal mapping"), ("no_specular", "specular"),
                        ("terrain_1layer", "terrain layers 2-5"), ("tex_tiny", "texture fetch bandwidth"),
                        ("tex_lod_bias", "fine mips (coarse LOD bias saves)"),
                        ("no_point_lights", "point lights (T-P3)"),
                        ("no_point_lights_unlit", "point lights + lighting/fog/grade (T-P3)"),
                        ("flat_no_blend", "fragment shading + blended draws (T-P3)")):
            g = get(v)
            if g is not None:
                lines.append(f"{what}: {ms(base - g):+.2f} ms ({100 * (base - g) / base:+.0f}%) [{v}]")
        for v, what in (("pl_framewide", "E6 per-draw point-light variants (pre-E6 frame-wide minus E6)"),
                        ("terrain_rowmajor", "E6 terrain band index order (row-major minus band)"),
                        ("mesh_lod_off", "E6 per-mesh LOD (full detail minus LOD)"),
                        ("vs_legacy", "T-V3 per-draw block static vertex programs (legacy minus T-V3)"),
                        ("lodblk_lod_off", "T-D1 LOD-block levels (full-detail blocks minus levels)")):
            g = get(v)
            if g is not None:
                lines.append(f"{what}: {ms(g - base):+.2f} ms saved ({100 * (g - base) / base:+.0f}%) [{v}]")
        # T-ALPHA: negative = the change saves GPU time against this run's baseline (run defaults)
        for v, what in (("at_solid_1", "T-ALPHA never-discarding alpha test opaque, same image"),
                        ("at_solid_2", "T-ALPHA never-discarding alpha test opaque, material program (normal maps)"),
                        ("at_prepass", "T-ALPHA alpha-test depth pre-pass, late (after opaque + terrain)"),
                        ("at_prepass_early", "T-ALPHA alpha-test depth pre-pass, early (before opaque)"),
                        ("at_f2b", "T-ALPHA alpha-test front-to-back bands"),
                        ("nm_lod_32", "T-ALPHA normal-map program LOD < 32 px"),
                        ("talpha_all", "T-ALPHA at_solid 2 + bands"),
                        ("talpha_off", "T-ALPHA all off (pre-T-ALPHA renderer)")):
            g = get(v)
            if g is not None:
                lines.append(f"{what}: {ms(g - base):+.2f} ms vs baseline ({100 * (g - base) / base:+.0f}%) [{v}]")
        # T-D1 per-draw GPU cost: extra draws are in the draws column; us per extra draw
        try:
            bd = int(first(rows, pose, "baseline", "draws"))
        except (TypeError, ValueError):
            bd = None
        for v, what in (("draw_dup", "fixed per-draw cost (same state, degenerate triangle)"),
                        ("draw_split", "per-draw cost incl. per-tile state (draw split in two; + shared vertices)")):
            g = get(v)
            try:
                vd = int(first(rows, pose, v, "draws"))
            except (TypeError, ValueError):
                vd = None
            if g is not None and bd and vd and vd > bd:
                lines.append(f"T-D1 {what}: {g - base:+.0f} us for {vd - bd} extra draws = "
                             f"{(g - base) / (vd - bd):.2f} us/draw -> {(g - base) / (vd - bd) * bd / 1000:.2f} ms "
                             f"({100 * (g - base) / (vd - bd) * bd / base:.0f}%) of this pose's {bd} draws [{v}]")
        g = get("draw_cpu_pad")
        if g is not None:
            lines.append(f"T-D1 control (draw_dup's CPU block build, no draw): {ms(g - base):+.2f} ms "
                         "(~0 = GPU time does not depend on CPU submit time; else read dup/split against it) [draw_cpu_pad]")
        r1 = get("baseline_run1")
        if r1 is not None:
            lines.append(f"run-1 timing method vs clean: {ms(r1):.2f} vs {ms(base):.2f} ms "
                         f"({ms(r1 - base):+.2f} ms; positive = run-1 numbers included display waits)")
        end = get("baseline_end")
        if end is not None:
            lines.append(f"drift (baseline_end - baseline): {ms(end - base):+.2f} ms")
        ds = first(rows, pose, "depth_store", "depth_probe_words")
        bp = first(rows, pose, "baseline", "depth_probe_words")
        if ds != "":
            lines.append(f"partial-render probe: baseline {bp} words changed, depth_store (positive control) {ds} "
                         "(control > 0 and baseline 0 = no parameter-buffer partial render)")
        out.append("\nDerived (costs are baseline minus variant; overlapping categories do not add up exactly):\n")
        out.extend(f"- {l}" for l in lines)
        summary.append((pose, base, clear, flat, half))
    if summary:
        out.append("\n## Summary\n")
        out.append("| pose | baseline ms | floor ms | fragment ms | pixel-proportional ms |")
        out.append("|---|---:|---:|---:|---:|")
        for pose, base, clear, flat, half in summary:
            out.append(f"| {pose} | {ms(base):.2f} | {fmt(ms(clear) if clear is not None else None)} | "
                       f"{fmt(ms(base - flat) if flat is not None else None)} | "
                       f"{fmt(ms((base - half) * 4 / 3) if half is not None else None)} |")
    return "\n".join(out) + "\n"


def main(argv):
    if len(argv) < 2 or argv[1] in ("-h", "--help"):
        print(__doc__.strip())
        return 2
    rows, meta = load(argv[1])
    text = report(rows, meta)
    if len(argv) >= 4 and argv[2] == "-o":
        with open(argv[3], "w") as f:
            f.write(text)
        print(f"wrote {argv[3]}")
    else:
        sys.stdout.write(text)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
