#!/usr/bin/env python3
"""Compare two benchmark runs and fail on regressions. File formats: see README.md.

  bench_compare.py BASELINE CANDIDATE [--skip N] [--thresholds FILE] [--allow-label-mismatch]
  bench_compare.py --self-test

BASELINE/CANDIDATE: a profiler .json, a profiler .csv, or a directory holding one of each.
Route results (scripts/bench_slice.sh, engine/app/route.c) carry a "label" (HOST / EMULATOR /
PREDICTED / HARDWARE); runs with different labels are not compared unless --allow-label-mismatch.
Exit: 0 no regression, 1 regression, 2 unusable input.
"""
import argparse
import csv
import json
import math
import pathlib
import sys
import tempfile

# metric -> (direction, relative limit, absolute limit). A change is a regression only when it
# moves in the bad direction by more than BOTH limits. direction: +1 higher is worse,
# -1 lower is worse, 0 informational (a change is reported as a warning only).
DEFAULTS = {
    "avg_ms": (+1, 0.05, 0.5),
    "median_ms": (+1, 0.05, 0.5),
    "p95_ms": (+1, 0.07, 1.0),
    "p99_ms": (+1, 0.10, 2.0),
    "low1_ms": (+1, 0.10, 2.0),
    "low01_ms": (+1, 0.15, 3.0),
    "cpu_ms": (+1, 0.07, 0.5),
    "cpu_p95_ms": (+1, 0.10, 0.5),
    "cpu_p99_ms": (+1, 0.15, 1.0),
    "avg_fps": (0, 0.05, 1.0),
    "low1_fps": (0, 0.10, 1.0),
    "hitches_per_1000": (+1, 0.0, 1.0),
    "zone:*": (+1, 0.10, 0.3),
    "draw_calls": (+1, 0.10, 5),
    "triangles": (+1, 0.10, 5000),
    "visible_objects": (0, 0.10, 5),
    "tex_resident_kb": (+1, 0.05, 1024),
    "gpu_mem_used_kb": (+1, 0.05, 1024),
    "mem_main_used_kb": (+1, 0.05, 1024),
    "stream_kib_s": (0, 0.20, 100),
    "stream_stalls": (+1, 0.0, 0.002),
    # route.c counters (bench/routes/README.md)
    "program_changes": (+1, 0.10, 5),
    "texture_changes": (+1, 0.10, 10),
    "mesh_resident_kb": (+1, 0.05, 1024),
    "terrain_resident_kb": (+1, 0.05, 512),
    "alloc_failures": (+1, 0.0, 0.002),
    "gpu_alloc_failures": (+1, 0.0, 0.002),
    "ub_binds": (+1, 0.10, 10),
    # E4 submit split timers (us, Vita only): timings, loose; meaningless in Vita3K
    "sort_us": (+1, 0.50, 300),
    "draw_us": (+1, 0.50, 1000),
    "res_failures": (+1, 0.0, 0.002),
    "draws_overflow": (+1, 0.0, 0.5),
    "refs_pending": (0, 0.25, 5),
    "counter:*": (0, 0.20, 1),
}


# CSV columns that describe the run rather than measure it.
NOT_METRICS = {"frame", "frame_ms", "hitch", "t_s", "cam_x", "cam_y", "cam_z", "track_err"}


class BadInput(Exception):
    pass


def percentile(sorted_values, pct):
    n = len(sorted_values)
    return sorted_values[(n * pct + 99) // 100 - 1]


def frame_stats(ms):
    """Same definitions as osk_prof_stats_from_sorted in engine/core/profile.c."""
    s = sorted(ms)
    n = len(s)
    avg = sum(s) / n
    median = s[n // 2] if n & 1 else (s[n // 2 - 1] + s[n // 2]) / 2
    slow = (n + 99) // 100
    low1 = sum(s[-slow:]) / slow
    slow01 = (n + 999) // 1000
    return {
        "low01_ms": sum(s[-slow01:]) / slow01,
        "avg_ms": avg,
        "median_ms": median,
        "p95_ms": s[(n * 95 + 99) // 100 - 1],
        "p99_ms": s[(n * 99 + 99) // 100 - 1],
        "low1_ms": low1,
        "avg_fps": 1000 / avg if avg else 0,
        "low1_fps": 1000 / low1 if low1 else 0,
        "hitches_per_1000": 1000 * sum(v > 1.5 * median for v in s) / n,
    }


def from_csv(path, skip):
    with open(path, newline="") as f:
        reader = csv.DictReader(f)
        if not reader.fieldnames or "frame_ms" not in reader.fieldnames:
            raise BadInput(f"{path}: no frame_ms column")
        rows = list(reader)[skip:]
    if not rows:
        raise BadInput(f"{path}: no frames after skipping {skip}")
    columns = {}
    for name in reader.fieldnames:
        try:
            columns[name] = [float(r[name]) for r in rows]
        except (TypeError, ValueError):
            raise BadInput(f"{path}: non-numeric or truncated column {name}")
        if not all(math.isfinite(v) for v in columns[name]):
            raise BadInput(f"{path}: non-finite value in column {name}")
    out = frame_stats(columns["frame_ms"])
    for name, values in columns.items():
        mean = sum(values) / len(values)
        if name in NOT_METRICS:
            continue
        if name == "cpu_ms":
            out["cpu_ms"] = mean
            ordered = sorted(values)
            out["cpu_p95_ms"] = percentile(ordered, 95)
            out["cpu_p99_ms"] = percentile(ordered, 99)
        elif name.endswith("_ms"):
            out["zone:" + name[:-3]] = mean
        else:
            out[name] = mean
    return out, len(rows)


def from_json(path):
    try:
        with open(path) as f:
            doc = json.load(f)
        window = doc["window"]
        out = {k: float(window[k]) for k in
               ("avg_ms", "median_ms", "p95_ms", "p99_ms", "low1_ms", "avg_fps", "low1_fps")}
        frames = int(window["frames"])
        if frames <= 0:
            raise BadInput(f"{path}: window has no frames")
        out["hitches_per_1000"] = 1000 * window["hitches"] / frames
        if "low01_ms" in window:
            out["low01_ms"] = float(window["low01_ms"])
        cpu = doc.get("cpu")
        if cpu:
            out["cpu_ms"] = float(cpu["avg_ms"])
            out["cpu_p95_ms"] = float(cpu["p95_ms"])
            out["cpu_p99_ms"] = float(cpu["p99_ms"])
        for name, zone in doc.get("zones", {}).items():
            out["zone:" + name] = float(zone["avg_ms"])
        for name, counter in doc.get("counters", {}).items():
            out[name] = float(counter["avg"])
    except (OSError, ValueError, KeyError, TypeError) as e:
        raise BadInput(f"{path}: not a profiler summary ({e!r})")
    return out, frames


def label_of(path):
    """Result label (HOST/EMULATOR/PREDICTED/HARDWARE...) from a route summary, or None."""
    path = pathlib.Path(path)
    candidates = sorted(path.glob("*.json")) if path.is_dir() else [path.with_suffix(".json"), path]
    for p in candidates:
        try:
            doc = json.loads(p.read_text())
        except (OSError, ValueError):
            continue
        if isinstance(doc, dict) and "label" in doc:
            return str(doc["label"])
    return None


def load(path, skip):
    """Returns (metrics, frame count). The CSV wins where both exist (it covers every frame)."""
    path = pathlib.Path(path)
    if path.is_dir():
        csvs, jsons = [], []
        for p in sorted(path.glob("*.csv")):
            with open(p, errors="replace") as f:
                if "frame_ms" in f.readline():
                    csvs.append(p)
        for p in sorted(path.glob("*.json")):
            try:
                if "window" in json.loads(p.read_text()):
                    jsons.append(p)
            except (ValueError, TypeError):
                raise BadInput(f"{p}: invalid JSON")
        if len(csvs) > 1 or len(jsons) > 1:
            raise BadInput(f"{path}: more than one result set; pass the file instead")
        files = jsons + csvs
    else:
        files = [path]
    if not files or not all(p.is_file() for p in files):
        raise BadInput(f"{path}: no benchmark results")
    metrics, frames = {}, 0
    for p in files:  # JSON first, so the CSV overrides it
        got, frames = from_csv(p, skip) if p.suffix == ".csv" else from_json(p)
        metrics.update(got)
    if metrics.get("avg_ms") and "stream_read_kb" in metrics:
        metrics["stream_kib_s"] = metrics.pop("stream_read_kb") * 1000 / metrics["avg_ms"]
    return metrics, frames


def rule_for(name, rules):
    if name in rules:
        return rules[name]
    return rules["zone:*" if name.startswith("zone:") else "counter:*"]


def compare(base, cand, rules):
    """Returns (rows, regressions, warnings)."""
    rows, regressions, warnings = [], [], []
    for name in list(base) + [k for k in cand if k not in base]:
        if name not in cand or name not in base:
            warnings.append(f"{name}: only in {'baseline' if name in base else 'candidate'}")
            continue
        b, c = base[name], cand[name]
        direction, rel, absolute = rule_for(name, rules)
        delta = c - b
        bad = delta * direction if direction else abs(delta)
        over = bad > absolute and bad > rel * abs(b)
        status = ""
        if over and direction:
            status = "REGRESSION"
            regressions.append(name)
        elif over:
            status = "changed"
            warnings.append(f"{name}: changed {b:.3f} -> {c:.3f}")
        elif direction and -bad > absolute and -bad > rel * abs(b):
            status = "better"
        pct = f"{100 * delta / b:+.1f}%" if b else "n/a"
        rows.append((name, b, c, pct, status))
    return rows, regressions, warnings


def run(base_path, cand_path, skip=0, thresholds=None, allow_label_mismatch=False):
    rules = dict(DEFAULTS)
    try:
        if thresholds:
            for name, v in json.loads(pathlib.Path(thresholds).read_text()).items():
                if name.startswith("_"):  # comments
                    continue
                direction = rule_for(name, rules)[0]
                rules[name] = (direction, float(v["rel"]), float(v["abs"]))
        base, base_n = load(base_path, skip)
        cand, cand_n = load(cand_path, skip)
    except (BadInput, OSError, ValueError, KeyError, TypeError) as e:
        print(f"bench_compare: {e}", file=sys.stderr)
        return 2
    base_label, cand_label = label_of(base_path), label_of(cand_path)
    if base_label and cand_label and base_label != cand_label and not allow_label_mismatch:
        print(f"bench_compare: label mismatch: baseline {base_label}, candidate {cand_label} "
              "(different platforms are not comparable; --allow-label-mismatch to override)", file=sys.stderr)
        return 2
    rows, regressions, warnings = compare(base, cand, rules)
    print(f"baseline {base_path} ({base_n} frames, {base_label or 'unlabelled'})\n"
          f"candidate {cand_path} ({cand_n} frames, {cand_label or 'unlabelled'})\n")
    print(f"{'metric':28}{'baseline':>13}{'candidate':>13}{'delta':>9}")
    for name, b, c, pct, status in rows:
        print(f"{name:28}{b:13.3f}{c:13.3f}{pct:>9}  {status}")
    if min(base_n, cand_n) < 100:
        warnings.append("fewer than 100 frames: percentiles are not meaningful")
    for p in (base_path, cand_path):
        summary = pathlib.Path(p) / "summary.txt"
        if summary.is_file() and "Vita3K" in summary.read_text(errors="replace"):
            warnings.append(f"{p} is a Vita3K run: its timings are not performance evidence")
    for label in {base_label, cand_label} & {"EMULATOR", "PREDICTED", "UNVERIFIED"}:
        warnings.append(f"{label} result: timings are not hardware performance evidence")
    for w in warnings:
        print(f"warning: {w}")
    if regressions:
        print(f"\nFAIL: {len(regressions)} regression(s): {', '.join(regressions)}")
        return 1
    print("\nOK: no regression beyond thresholds")
    return 0


def self_test():
    import contextlib
    import io

    def write(d, name, frame_ms, draws=100.0):
        p = pathlib.Path(d) / name
        lines = ["frame,frame_ms,cpu_ms,hitch,cull_ms,draw_calls,stream_read_kb"]
        lines += [f"{i},{v},{v / 2},0,1.0,{draws},16" for i, v in enumerate(frame_ms)]
        p.write_text("\n".join(lines) + "\n")
        return p

    def code(*args):
        with contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()):
            return run(*args)

    s = frame_stats([float(v) for v in range(1, 201)])
    assert (s["median_ms"], s["p95_ms"], s["p99_ms"], s["low1_ms"]) == (100.5, 190, 198, 199.5), s

    with tempfile.TemporaryDirectory() as d:
        base = write(d, "base.csv", [33.0] * 300)
        assert code(base, base) == 0
        assert code(base, write(d, "noise.csv", [33.3] * 300)) == 0
        assert code(base, write(d, "slow.csv", [36.0] * 300)) == 1
        assert code(base, write(d, "spiky.csv", [33.0] * 294 + [120.0] * 6)) == 1
        assert code(base, write(d, "draws.csv", [33.0] * 300, draws=150.0)) == 1
        assert code(write(d, "slow.csv", [36.0] * 300), base) == 0  # improvement
        assert code(base, pathlib.Path(d) / "missing.csv") == 2
        (pathlib.Path(d) / "bad.csv").write_text("frame,frame_ms\n0,nan\n")
        assert code(base, pathlib.Path(d) / "bad.csv") == 2

        summary = {"window": {"frames": 600, "avg_ms": 33.0, "median_ms": 33.0, "p95_ms": 34.0,
                              "p99_ms": 35.0, "min_ms": 32.0, "max_ms": 36.0, "low1_ms": 35.5,
                              "avg_fps": 30.3, "low1_fps": 28.2, "hitches": 0},
                   "zones": {"cull": {"avg_ms": 1.0, "max_ms": 2.0}},
                   "counters": {"draw_calls": {"avg": 100, "max": 120}}}
        a = pathlib.Path(d) / "a.json"
        a.write_text(json.dumps(summary))
        summary["zones"]["cull"]["avg_ms"] = 2.0
        b = pathlib.Path(d) / "b.json"
        b.write_text(json.dumps(summary))
        assert code(a, a) == 0 and code(a, b) == 1
        t = pathlib.Path(d) / "t.json"
        t.write_text(json.dumps({"zone:cull": {"rel": 2.0, "abs": 5.0}}))
        assert code(a, b, 0, t) == 0
        # route summaries: labels, 0.1% low, cpu block, pose columns ignored
        summary["zones"]["cull"]["avg_ms"] = 1.0
        summary.update(label="HOST", cpu={"avg_ms": 1.0, "p95_ms": 1.5, "p99_ms": 2.0})
        summary["window"]["low01_ms"] = 36.0
        h = pathlib.Path(d) / "h.json"
        h.write_text(json.dumps(summary))
        assert code(h, h) == 0
        summary["label"] = "EMULATOR"
        e = pathlib.Path(d) / "e.json"
        e.write_text(json.dumps(summary))
        assert code(h, e) == 2 and code(h, e, 0, None, True) == 0
        summary.update(label="HOST", cpu={"avg_ms": 1.0, "p95_ms": 3.0, "p99_ms": 2.0})
        c = pathlib.Path(d) / "c.json"
        c.write_text(json.dumps(summary))
        assert code(h, c) == 1
        lines = ["frame,t_s,frame_ms,cpu_ms,hitch,cam_x,track_err"]
        p1 = pathlib.Path(d) / "pose1.csv"
        p1.write_text("\n".join(lines + [f"{i},{i/30},33,1,0,{i},0" for i in range(200)]) + "\n")
        p2 = pathlib.Path(d) / "pose2.csv"
        p2.write_text("\n".join(lines + [f"{i},{i/30},33,1,0,{5*i},90" for i in range(200)]) + "\n")
        assert code(p1, p2) == 0
        assert frame_stats([1.0] * 999 + [100.0])["low01_ms"] == 100.0
    print("bench_compare self-test: OK")
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("baseline", nargs="?")
    ap.add_argument("candidate", nargs="?")
    ap.add_argument("--skip", type=int, default=0, help="drop the first N CSV frames (warm-up)")
    ap.add_argument("--thresholds", help='JSON: {"metric": {"rel": 0.1, "abs": 1.0}}')
    ap.add_argument("--allow-label-mismatch", action="store_true",
                    help="compare runs from different platforms (HOST vs EMULATOR ...)")
    ap.add_argument("--self-test", action="store_true")
    args = ap.parse_args()
    if args.self_test:
        return self_test()
    if not args.baseline or not args.candidate or args.skip < 0:
        ap.error("need BASELINE and CANDIDATE")
    return run(args.baseline, args.candidate, args.skip, args.thresholds, args.allow_label_mismatch)


if __name__ == "__main__":
    sys.exit(main())
