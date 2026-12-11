#!/usr/bin/env python3
"""Automated OpenSK-Vita verification & hardware benchmark runner.

Covers all overhaul scenarios across Host, muted Vita3K, and USB-connected physical PS Vita:
  - Host unit/integration suite (86 tests: culling, streaming, save roundtrip, quests, actors, shaders)
  - Muted Vita3K visual & stability regression check (via scripts/vita3k_run.sh, audio always muted)
  - Physical PS Vita 7-route hardware benchmark (indoor, outdoor, vegetation, vista, lighting, shadows, flythrough)
  - Physical PS Vita extended scenarios (bench/routes_full)
  - Physical PS Vita MQ101 opening sequence end-to-end capture (cart ride -> Helgen -> dismount -> chopping block -> Alduin)

Examples:
  python3 scripts/verify_overhaul.py --host
  python3 scripts/verify_overhaul.py --vita3k
  python3 scripts/verify_overhaul.py --vita-routes --tag final_verify
  python3 scripts/verify_overhaul.py --vita-intro --tag mq101_verify
  python3 scripts/verify_overhaul.py --compare bench/hardware/<dir_a> bench/hardware/<dir_b>
"""
from __future__ import annotations

import argparse
import glob
import json
import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def run(cmd: list[str], env: dict[str, str] | None = None, check: bool = True) -> int:
    print(f"[verify] $ {' '.join(cmd)}", flush=True)
    rc = subprocess.run(cmd, cwd=ROOT, env=env).returncode
    if check and rc != 0:
        sys.exit(rc)
    return rc


def build_preset(preset: str) -> None:
    run(["cmake", "--build", "--preset", preset, "-j8"])


def run_host() -> None:
    build_preset("host")
    run(["ctest", "--preset", "host", "--output-on-failure", "-j8"])


def find_vita3k() -> Path | None:
    candidates = [
        os.environ.get("VITA3K_BIN", ""),
        "/Applications/Vita3K.app/Contents/MacOS/Vita3K",
        str(Path.home() / "vita3k/Vita3K.app/Contents/MacOS/Vita3K"),
    ]
    for c in candidates:
        if c and Path(c).is_file() and os.access(c, os.X_OK):
            return Path(c)
    return None


def run_vita3k(seconds: int, tag: str) -> None:
    build_preset("vita")
    v3k = find_vita3k()
    if not v3k:
        print("[verify] ERROR: Vita3K binary not found (set VITA3K_BIN).", file=sys.stderr)
        sys.exit(2)
    env = dict(os.environ)
    env["VITA3K_BIN"] = str(v3k)
    out_dir = ROOT / "build" / "vita3k_results" / tag
    if out_dir.exists():
        shutil.rmtree(out_dir)
    vpk = ROOT / "build" / "vita" / "engine" / "app" / "OpenSKVita.vpk"
    run(
        [
            "bash",
            "scripts/vita3k_run.sh",
            "--vpk",
            str(vpk),
            "--seconds",
            str(seconds),
            "--window-shot",
            str(max(12, seconds - 5)),
            "--out",
            str(out_dir),
        ],
        env=env,
    )
    log_path = out_dir / "log.txt"
    if log_path.exists():
        txt = log_path.read_text(errors="replace")
        print(f"[verify] Vita3K muted run ok: {out_dir} ({len(txt.splitlines())} log lines)")


def summarize_hw_dir(hw_dir: Path) -> dict[str, dict]:
    results = {}
    for p in sorted(glob.glob(str(hw_dir / "bench_*_summary.json"))):
        d = json.loads(Path(p).read_text())
        r = d["route"]
        u = d["hitch_attribution"]["window_unsampled"]
        hc = d["hitch_attribution"]["hitch_classes"]
        q = d["quality"]
        c = d["counters"]
        results[r] = {
            "avg_ms": u["avg_ms"],
            "p50_ms": u["p50_ms"],
            "p95_ms": u["p95_ms"],
            "hitches": u["hitches"],
            "gpu_p50_ms": q.get("gpu_p50_ms", 0.0),
            "gpu_p95_ms": q.get("gpu_p95_ms", 0.0),
            "cpu_avg_ms": d["cpu"]["avg_ms"],
            "cpu_sim_hitches": hc.get("cpu_sim", 0),
            "sync_io": hc.get("sync_io", 0),
            "alloc_fail": d.get("alloc_failures", 0),
            "draws": c["draw_calls"]["avg"],
            "tris": c["triangles"]["avg"],
        }
    return results


def print_hw_summary(hw_dir: Path) -> None:
    res = summarize_hw_dir(hw_dir)
    if not res:
        print(f"[verify] No bench_*_summary.json found in {hw_dir}")
        return
    print(f"\n=== Physical PS Vita Summary: {hw_dir.name} ===")
    print(f"{'Route':30s} {'avg ms':>7s} {'FPS':>6s} {'p50':>6s} {'p95':>6s} {'hitch':>6s} {'cpuSim':>6s} {'gpu50':>6s} {'draws':>6s} {'tris':>7s}")
    for r, m in res.items():
        fps = 1000.0 / m["avg_ms"] if m["avg_ms"] > 0 else 0.0
        print(
            f"{r:30s} {m['avg_ms']:7.2f} {fps:6.1f} {m['p50_ms']:6.2f} {m['p95_ms']:6.2f} "
            f"{m['hitches']:6d} {m['cpu_sim_hitches']:6d} {m['gpu_p50_ms']:6.2f} "
            f"{m['draws']:6.0f} {m['tris']/1e3:6.1f}k"
        )


def compare_hw(dir_a: Path, dir_b: Path) -> None:
    a = summarize_hw_dir(dir_a)
    b = summarize_hw_dir(dir_b)
    print(f"\n=== Hardware Comparison: {dir_a.name} -> {dir_b.name} ===")
    print(f"{'Route':30s} {'A avg':>7s} {'B avg':>7s} {'delta':>7s} | {'A hitch':>7s} {'B hitch':>7s} | {'A gpu50':>7s} {'B gpu50':>7s}")
    for r in sorted(set(a) & set(b)):
        da = b[r]["avg_ms"] - a[r]["avg_ms"]
        print(
            f"{r:30s} {a[r]['avg_ms']:7.2f} {b[r]['avg_ms']:7.2f} {da:+7.2f} | "
            f"{a[r]['hitches']:7d} {b[r]['hitches']:7d} | "
            f"{a[r]['gpu_p50_ms']:7.2f} {b[r]['gpu_p50_ms']:7.2f}"
        )


def run_vita_routes(routes_dir: str, tag: str, gpu_timing: bool, allow_dirty: bool) -> None:
    build_preset("vita")
    cmd = ["python3", "scripts/vita_usb.py", "run", "--eboot", "--routes", routes_dir, "--tag", tag]
    if allow_dirty:
        cmd.append("--allow-dirty")
    if gpu_timing:
        cmd += ["--file", "gfx_gpu_timing=60"]
    run(cmd)
    matches = sorted((ROOT / "bench" / "hardware").glob(f"*_{tag}"))
    if matches:
        print_hw_summary(matches[-1])


def run_vita_intro(seconds: int, tag: str, allow_dirty: bool) -> None:
    build_preset("vita")
    shots = "2400 3600 6000 7500 9000 12000 13500 15000 16500 18000 19500"
    cmd = [
        "python3",
        "scripts/vita_usb.py",
        "run",
        "--eboot",
        "--file",
        f"intro.txt={seconds}",
        "--file",
        f"shots.txt={shots}",
        "--timeout",
        str(seconds + 180),
        "--tag",
        tag,
    ]
    if allow_dirty:
        cmd.append("--allow-dirty")
    run(cmd)


def main() -> None:
    ap = argparse.ArgumentParser(description="OpenSK-Vita overhaul automated test & benchmark suite")
    ap.add_argument("--host", action="store_true", help="Build host preset and run full 86-test ctest suite")
    ap.add_argument("--vita3k", action="store_true", help="Build Vita VPK and run muted Vita3K regression check")
    ap.add_argument("--vita3k-seconds", type=int, default=35, help="Duration for Vita3K run (default 35s)")
    ap.add_argument("--vita-routes", action="store_true", help="Run 7 standard routes on physical PS Vita")
    ap.add_argument("--vita-full", action="store_true", help="Run extended bench/routes_full on physical PS Vita")
    ap.add_argument("--vita-intro", action="store_true", help="Run end-to-end MQ101 intro capture on physical PS Vita")
    ap.add_argument("--intro-seconds", type=int, default=450, help="Duration for MQ101 intro capture (default 450s)")
    ap.add_argument("--gpu-timing", action="store_true", help="Enable gfx_gpu_timing=60 on Vita route runs")
    ap.add_argument("--allow-dirty", action="store_true", help="Pass --allow-dirty to vita_usb.py")
    ap.add_argument("--tag", default="verify", help="Tag for output directories")
    ap.add_argument("--compare", nargs=2, metavar=("DIR_A", "DIR_B"), help="Compare two bench/hardware directories")
    args = ap.parse_args()

    if args.compare:
        compare_hw(Path(args.compare[0]), Path(args.compare[1]))
        return
    if not any([args.host, args.vita3k, args.vita_routes, args.vita_full, args.vita_intro]):
        ap.print_help()
        sys.exit(1)

    if args.host:
        run_host()
    if args.vita3k:
        run_vita3k(args.vita3k_seconds, args.tag)
    if args.vita_routes:
        run_vita_routes("bench/routes", args.tag, args.gpu_timing, args.allow_dirty)
    if args.vita_full:
        run_vita_routes("bench/routes_full", f"{args.tag}_full", args.gpu_timing, args.allow_dirty)
    if args.vita_intro:
        run_vita_intro(args.intro_seconds, f"{args.tag}_intro", args.allow_dirty)


if __name__ == "__main__":
    main()
