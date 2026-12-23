#!/usr/bin/env python3
"""Automated Visual Test Suite for OpenSK-Vita (Host osk-view, Physical PS Vita USB, and Real PC Skyrim LE).

All game-derived images are written strictly outside the repository under ~/OpenSK-Vita-shots/
(never committed to git).

Modes:
  --mode host          Render 8 canonical real-Skyrim scenes in parallel with osk-view (960x544),
                       check pixel/luminance/contrast/missing-texture invariants, diff against
                       stored baselines via img-diff, and generate a labeled contact sheet.
  --mode vita          Run fast 4-scene visual routes + matched capture.txt shots (+ optional menu
                       captures) on a USB-connected physical PS Vita via scripts/vita_usb.py, check
                       hardware telemetry (0 crashes, 0 alloc fails, 0 sync IO, FPS) and pixel
                       invariants, diff Vita captures vs osk-view & baselines, and build a sheet.
  --mode skyrim-match  Run real retail PC Skyrim LE (~/Applications/Skyrim.app) at 960x544 using
                       FNV_INPUT_SCRIPT + console bat file to capture matched reference shots and
                       run 3-way img-diff (Physical Vita vs Real Skyrim LE vs osk-view).
"""
from __future__ import annotations

import argparse
import concurrent.futures
import glob
import json
import os
import re
import shutil
import subprocess
import sys
import time
from datetime import datetime
from pathlib import Path
from PIL import Image, ImageDraw, ImageStat

ROOT = Path(__file__).resolve().parent.parent
DATA_DIR = Path(os.environ.get("OSK_DATA", Path.home() / "OpenSK-Vita-data"))
SHOTS_ROOT = Path.home() / "OpenSK-Vita-shots"
BASELINE_ROOT = SHOTS_ROOT / "visual_baselines"
SKYRIM_APP = Path.home() / "Applications" / "Skyrim.app" / "Contents" / "MacOS" / "Skyrim"
SKYRIM_GAME_DIR = Path.home() / "Library" / "Application Support" / "Steam" / "steamapps" / "common" / "Skyrim"
OSK_VIEW = ROOT / "build" / "host" / "tools" / "osk-view"
IMG_DIFF = ROOT / "build" / "host" / "tools" / "img-diff"

# 8 canonical real-Skyrim viewpoints covering noon/dusk/night, clear/fog/snow weather, water, village, tundra, forest, mountain.
HOST_SCENES = [
    {
        "name": "riverwood_noon",
        "weather": "SkyrimClearFF",
        "weather_id": "0010A23B",
        "hour": 12.0,
        "x": 18432, "y": -47104, "eye": 128, "yaw": 30, "pitch": 0, "radius": 3,
        "min_luma": 35.0, "max_luma": 235.0, "min_std": 18.0,
    },
    {
        "name": "riverwood_dusk",
        "weather": "SkyrimClearFF",
        "weather_id": "0010A23B",
        "hour": 18.5,
        "x": 18432, "y": -47104, "eye": 128, "yaw": 30, "pitch": 0, "radius": 3,
        "min_luma": 15.0, "max_luma": 215.0, "min_std": 12.0,
    },
    {
        "name": "riverwood_night",
        "weather": "SkyrimClearFF",
        "weather_id": "0010A23B",
        "hour": 23.0,
        "x": 18432, "y": -47104, "eye": 128, "yaw": 30, "pitch": 0, "radius": 3,
        "min_luma": 4.0, "max_luma": 135.0, "min_std": 6.0,
    },
    {
        "name": "riverwood_bridge",
        "weather": "SkyrimClearFF",
        "weather_id": "0010A23B",
        "hour": 12.0,
        "x": 22528, "y": -38912, "eye": 128, "yaw": 200, "pitch": -4, "radius": 3,
        "min_luma": 30.0, "max_luma": 235.0, "min_std": 16.0,
    },
    {
        "name": "riverwood_fog",
        "weather": "SkyrimFogFF",
        "weather_id": "0010A23E",
        "hour": 12.0,
        "x": 18432, "y": -47104, "eye": 128, "yaw": 30, "pitch": 0, "radius": 3,
        "min_luma": 35.0, "max_luma": 235.0, "min_std": 12.0,
    },
    {
        "name": "whiterun_approach",
        "weather": "SkyrimClearTU",
        "weather_id": "0010A240",
        "hour": 12.0,
        "x": 16500, "y": -13000, "eye": 200, "yaw": 40, "pitch": 1, "radius": 3,
        "min_luma": 35.0, "max_luma": 240.0, "min_std": 16.0,
    },
    {
        "name": "valley_forest",
        "weather": "SkyrimClearFF",
        "weather_id": "0010A23B",
        "hour": 12.0,
        "x": 15500, "y": -49000, "eye": 150, "yaw": 200, "pitch": 0, "radius": 3,
        "min_luma": 25.0, "max_luma": 235.0, "min_std": 15.0,
    },
    {
        "name": "mountain_snow",
        "weather": "SkyrimClearSN",
        "weather_id": "0010A244",
        "hour": 12.0,
        "x": 16000, "y": -46000, "z": 1500, "yaw": 285, "pitch": 3, "radius": 3,
        "min_luma": 35.0, "max_luma": 245.0, "min_std": 16.0,
    },
]

# Matched exterior camera viewpoints shared by Vita capture.txt, osk-view, and Real PC Skyrim LE.
# View 0 is the exact Skyrim.esm Riverwood COCMarkerHeading (17224.8, -47204.5, -51.9 + 116 eye = 64.1, yaw 58.7),
# which `sStartingCell=Riverwood` spawns Real PC Skyrim LE at deterministically with zero console hacks.
MATCHED_CAPTURE_VIEWS = [
    {
        "name": "match_riverwood_coc",
        "gx": 4, "gy": -12,
        "x": 17224.8, "y": -47204.5, "z": 64.1, "yaw": 58.7, "pitch": 0.0,
        "hour": 8.0, "weather_id": "0010A23B", "weather": "SkyrimClearFF",
        "starting_cell": "Riverwood",
    },
    {
        "name": "match_riverwood_bridge",
        "gx": 5, "gy": -10,
        "x": 22528.0, "y": -38912.0, "z": 360.0, "yaw": 200.0, "pitch": -4.0,
        "hour": 12.0, "weather_id": "0010A23B", "weather": "SkyrimClearFF",
    },
]


def analyze_image(path: Path) -> dict:
    """Compute basic pixel-level visual sanity metrics (luma, contrast, magenta ratio, black/white ratio)."""
    img = Image.open(path).convert("RGB")
    w, h = img.size
    gray = img.convert("L")
    st = ImageStat.Stat(gray)
    mean_luma = st.mean[0]
    std_luma = st.stddev[0]

    # Sample every 4th pixel for fast magenta/black/white spike detection (~32k pixels for 960x544)
    small = img.resize((w // 2, h // 2), Image.Resampling.NEAREST)
    px = list(small.get_flattened_data() if hasattr(small, "get_flattened_data") else small.getdata())
    n = max(1, len(px))
    magenta = sum(1 for r, g, b in px if r > 220 and b > 220 and g < 40)
    pure_black = sum(1 for r, g, b in px if r < 3 and g < 3 and b < 3)
    pure_white = sum(1 for r, g, b in px if r > 252 and g > 252 and b > 252)

    # Top-quarter (sky/ceiling) vs bottom-quarter (ground/floor) mean luma
    top_luma = ImageStat.Stat(gray.crop((0, 0, w, h // 4))).mean[0]
    bot_luma = ImageStat.Stat(gray.crop((0, 3 * h // 4, w, h))).mean[0]

    return {
        "width": w,
        "height": h,
        "mean_luma": round(mean_luma, 2),
        "std_luma": round(std_luma, 2),
        "top_luma": round(top_luma, 2),
        "bot_luma": round(bot_luma, 2),
        "magenta_pct": round(100.0 * magenta / n, 3),
        "black_pct": round(100.0 * pure_black / n, 2),
        "white_pct": round(100.0 * pure_white / n, 2),
    }


def run_img_diff(img_a: Path, img_b: Path, heatmap: Path | None = None) -> dict:
    """Run build/host/tools/img-diff and parse PSNR / SSIM / MAE."""
    if not IMG_DIFF.is_file():
        return {"error": f"img-diff missing at {IMG_DIFF}"}
    cmd = [str(IMG_DIFF), str(img_a), str(img_b), "--resize"]
    if heatmap:
        cmd += ["--heatmap", str(heatmap)]
    r = subprocess.run(cmd, capture_output=True, text=True)
    out = (r.stdout + "\n" + r.stderr).strip()
    metrics = {"raw": out, "rc": r.returncode}
    for key, pat in [
        ("psnr", r"PSNR[^0-9.-]*([0-9.]+|inf)"),
        ("ssim", r"SSIM[^0-9.-]*([0-9.]+)"),
        ("mae", r"MAE[^0-9.-]*([0-9.]+)"),
        ("de76", r"dE[^0-9.-]*([0-9.]+)"),
    ]:
        m = re.search(pat, out, re.I)
        if m:
            metrics[key] = float("inf") if m.group(1).lower() == "inf" else float(m.group(1))
    return metrics


def make_contact_sheet(items: list[tuple[str, Path]], out_png: Path, cols: int = 2, thumb_w: int = 480, thumb_h: int = 272) -> None:
    """Create a labeled grid contact sheet PNG from (label, image_path) pairs."""
    valid = [(lbl, p) for lbl, p in items if p.is_file()]
    if not valid:
        return
    rows = (len(valid) + cols - 1) // cols
    hdr_h = 26
    sheet = Image.new("RGB", (cols * thumb_w, rows * (thumb_h + hdr_h)), (20, 22, 26))
    draw = ImageDraw.Draw(sheet)
    for idx, (lbl, p) in enumerate(valid):
        r, c = divmod(idx, cols)
        x0, y0 = c * thumb_w, r * (thumb_h + hdr_h)
        draw.rectangle([x0, y0, x0 + thumb_w, y0 + hdr_h], fill=(32, 36, 44))
        draw.text((x0 + 8, y0 + 6), lbl[:68], fill=(235, 240, 248))
        im = Image.open(p).convert("RGB").resize((thumb_w, thumb_h), Image.Resampling.LANCZOS)
        sheet.paste(im, (x0, y0 + hdr_h))
    sheet.save(out_png)


def render_osk_view_scene(scene: dict, out_png: Path) -> tuple[str, dict]:
    """Render one scene with osk-view at 960x544 and check pixel invariants."""
    cmd = [
        str(OSK_VIEW), "--data", str(DATA_DIR),
        "--x", str(scene["x"]), "--y", str(scene["y"]),
        "--yaw", str(scene["yaw"]), "--pitch", str(scene["pitch"]),
        "--radius", str(scene.get("radius", 3)),
        "--w", "960", "--h", "544",
        "--weather", scene["weather"],
        "--hour", str(scene["hour"]),
        "--stats", "--out", str(out_png),
    ]
    if "z" in scene:
        cmd += ["--z", str(scene["z"])]
    else:
        cmd += ["--eye", str(scene.get("eye", 128))]
    t0 = time.monotonic()
    r = subprocess.run(cmd, capture_output=True, text=True)
    dt = time.monotonic() - t0
    if r.returncode != 0 or not out_png.is_file():
        return scene["name"], {"ok": False, "error": f"osk-view exit {r.returncode}: {r.stderr[-400:]}", "time_s": round(dt, 2)}

    stats = analyze_image(out_png)
    failures = []
    if stats["width"] != 960 or stats["height"] != 544:
        failures.append(f"unexpected size {stats['width']}x{stats['height']}")
    if stats["mean_luma"] < scene["min_luma"] or stats["mean_luma"] > scene["max_luma"]:
        failures.append(f"mean_luma {stats['mean_luma']} outside [{scene['min_luma']}, {scene['max_luma']}]")
    if stats["std_luma"] < scene["min_std"]:
        failures.append(f"std_luma {stats['std_luma']} < {scene['min_std']} (flat/collapsed frame)")
    if stats["magenta_pct"] > 0.5:
        failures.append(f"magenta_pct {stats['magenta_pct']}% > 0.5% (missing texture)")
    if stats["black_pct"] > 85.0:
        failures.append(f"black_pct {stats['black_pct']}% > 85%")

    return scene["name"], {
        "ok": not failures,
        "failures": failures,
        "stats": stats,
        "time_s": round(dt, 2),
        "png": str(out_png),
    }


def run_host_visual(args) -> int:
    if not OSK_VIEW.is_file() or not IMG_DIFF.is_file():
        print("[visual-host] Building osk-view and img-diff...", flush=True)
        subprocess.check_call(["cmake", "--build", "--preset", "host", "--target", "osk-view", "img-diff", "-j8"], cwd=ROOT)
    if not (DATA_DIR / "world_tamriel.osk").is_file():
        print(f"[visual-host] SKIP: converted data missing in {DATA_DIR}")
        return 0

    ts = datetime.now().strftime("%Y%m%d_%H%M%S")
    out_dir = Path(args.out) if args.out else (SHOTS_ROOT / f"visual_host_{ts}")
    out_dir.mkdir(parents=True, exist_ok=True)
    base_dir = BASELINE_ROOT / "host"

    t0 = time.monotonic()
    results: dict[str, dict] = {}
    with concurrent.futures.ThreadPoolExecutor(max_workers=min(8, os.cpu_count() or 4)) as ex:
        futs = {ex.submit(render_osk_view_scene, sc, out_dir / f"{sc['name']}.png"): sc for sc in HOST_SCENES}
        for fut in concurrent.futures.as_completed(futs):
            nm, res = fut.result()
            results[nm] = res

    # Cross-scene lighting invariant: noon > dusk > night in Riverwood
    cross_failures = []
    if all(k in results and results[k].get("stats") for k in ("riverwood_noon", "riverwood_dusk", "riverwood_night")):
        ln = results["riverwood_noon"]["stats"]["mean_luma"]
        ld = results["riverwood_dusk"]["stats"]["mean_luma"]
        lt = results["riverwood_night"]["stats"]["mean_luma"]
        if not (ln > ld > lt):
            cross_failures.append(f"TOD luma ordering violated: noon={ln}, dusk={ld}, night={lt}")

    # Baseline comparison or update
    if args.update_baseline:
        base_dir.mkdir(parents=True, exist_ok=True)
        for sc in HOST_SCENES:
            src = out_dir / f"{sc['name']}.png"
            if src.is_file():
                shutil.copy2(src, base_dir / f"{sc['name']}.png")
        print(f"[visual-host] Updated baselines in {base_dir}")
    elif base_dir.is_dir():
        for sc in HOST_SCENES:
            nm = sc["name"]
            cur = out_dir / f"{nm}.png"
            ref = base_dir / f"{nm}.png"
            if cur.is_file() and ref.is_file():
                dm = run_img_diff(ref, cur, out_dir / f"{nm}_diff.png")
                results[nm]["baseline_diff"] = dm
                if "psnr" in dm and dm["psnr"] < args.min_psnr:
                    results[nm]["ok"] = False
                    results[nm].setdefault("failures", []).append(f"PSNR {dm['psnr']:.2f} < {args.min_psnr}")
                if "ssim" in dm and dm["ssim"] < args.min_ssim:
                    results[nm]["ok"] = False
                    results[nm].setdefault("failures", []).append(f"SSIM {dm['ssim']:.4f} < {args.min_ssim}")

    elapsed = time.monotonic() - t0
    sheet_items = []
    passed = 0
    print(f"\n=== Host Visual Suite ({len(HOST_SCENES)} scenes in {elapsed:.1f}s) ===")
    print(f"{'Scene':20s} {'Status':6s} {'Luma':>6s} {'Std':>6s} {'Mag%':>6s} {'PSNR':>7s} {'SSIM':>7s} {'Time':>5s}")
    for sc in HOST_SCENES:
        nm = sc["name"]
        r = results[nm]
        st = r.get("stats", {})
        bd = r.get("baseline_diff", {})
        psnr_s = f"{bd['psnr']:.1f}" if "psnr" in bd else "—"
        ssim_s = f"{bd['ssim']:.4f}" if "ssim" in bd else "—"
        tag = "PASS" if r["ok"] else "FAIL"
        if r["ok"]:
            passed += 1
        print(
            f"{nm:20s} {tag:6s} {st.get('mean_luma', 0):6.1f} {st.get('std_luma', 0):6.1f} "
            f"{st.get('magenta_pct', 0):6.2f} {psnr_s:>7s} {ssim_s:>7s} {r.get('time_s', 0):4.1f}s"
        )
        if not r["ok"]:
            print(f"  -> {r.get('failures') or r.get('error')}")
        sheet_items.append((f"{nm} [{tag}] L={st.get('mean_luma',0):.0f} S={st.get('std_luma',0):.0f}", out_dir / f"{nm}.png"))

    for cf in cross_failures:
        print(f"FAIL cross-scene invariant: {cf}")

    sheet_path = out_dir / "contact_sheet.png"
    make_contact_sheet(sheet_items, sheet_path, cols=2)
    report = {
        "mode": "host",
        "elapsed_s": round(elapsed, 2),
        "passed": passed,
        "total": len(HOST_SCENES),
        "cross_failures": cross_failures,
        "scenes": results,
        "contact_sheet": str(sheet_path),
    }
    (out_dir / "report.json").write_text(json.dumps(report, indent=2))
    print(f"Visual report -> {out_dir}/report.json")
    print(f"Contact sheet -> {sheet_path}")
    return 0 if (passed == len(HOST_SCENES) and not cross_failures) else 1


def bmp_to_png(bmp_path: Path, png_path: Path) -> Path:
    im = Image.open(bmp_path).convert("RGB")
    im.save(png_path)
    return png_path


def run_vita_visual(args) -> int:
    """Run automated visual & hardware telemetry tests on a USB-connected physical PS Vita."""
    if not args.no_build:
        print("[visual-vita] Building Vita preset...", flush=True)
        subprocess.check_call(["cmake", "--build", "--preset", "vita", "-j8"], cwd=ROOT)

    # Confirm Vita USB link is alive first
    st_r = subprocess.run([sys.executable, "scripts/vita_usb.py", "status"], cwd=ROOT, capture_output=True, text=True)
    if st_r.returncode != 0:
        print(f"[visual-vita] ERROR: Vita not reachable over USB:\n{st_r.stdout}{st_r.stderr}", file=sys.stderr)
        return 2
    print(f"[visual-vita] {st_r.stdout.strip()}", flush=True)

    ts = datetime.now().strftime("%Y%m%d_%H%M%S")
    tag = args.tag or f"visual_{ts}"
    out_dir = Path(args.out) if args.out else (SHOTS_ROOT / f"visual_vita_{tag}")
    out_dir.mkdir(parents=True, exist_ok=True)

    failures = []
    sheet_items: list[tuple[str, Path]] = []
    hw_summary = {}

    # 1. Run fast 4-scene visual route suite WITHOUT route_shots.txt so BMP disk stalls never skew 60-FPS telemetry!
    print("[visual-vita] Pass 1: running bench/routes_visual (clean 60-FPS telemetry, no BMP stalls) on physical Vita...", flush=True)
    cmd = [
        sys.executable, "scripts/vita_usb.py", "run",
        "--eboot", "--allow-dirty",
        "--routes", "bench/routes_visual",
        "--file", "gfx_gpu_timing=60",
        "--timeout", "10",
        "--tag", f"{tag}_routes",
    ]
    r = subprocess.run(cmd, cwd=ROOT)
    if r.returncode != 0:
        failures.append(f"vita_usb routes_visual exited {r.returncode}")

    # Collect hardware telemetry & screenshots from latest bench/hardware/*_{tag}_routes and ~/OpenSK-Vita-shots/*
    hw_dirs = sorted((ROOT / "bench" / "hardware").glob(f"*_{tag}_routes*"))
    shot_dirs = sorted(SHOTS_ROOT.glob(f"*_{tag}_routes*"))
    if hw_dirs:
        hdir = hw_dirs[-1]
        if list(hdir.glob("psp2core-*")):
            failures.append(f"CRASH: core dump found in {hdir}")
        for sp in sorted(hdir.glob("bench_*_summary.json")):
            d = json.loads(sp.read_text())
            rn = d["route"]
            u = d["hitch_attribution"]["window_unsampled"]
            hc = d["hitch_attribution"]["hitch_classes"]
            hw_summary[rn] = {
                "avg_ms": u["avg_ms"],
                "fps": round(1000.0 / u["avg_ms"], 1) if u["avg_ms"] > 0 else 0.0,
                "p95_ms": u["p95_ms"],
                "hitches": u["hitches"],
                "sync_io": hc.get("sync_io", 0),
                "alloc_fail": d.get("alloc_failures", 0),
                "draws": d["counters"]["draw_calls"]["avg"],
                "tris": d["counters"]["triangles"]["avg"],
            }
            if d.get("alloc_failures", 0) > 0:
                failures.append(f"{rn}: alloc_failures={d['alloc_failures']}")
            if hc.get("sync_io", 0) > 0:
                failures.append(f"{rn}: sync_io={hc['sync_io']}")
    if shot_dirs:
        sdir = shot_dirs[-1]
        for bmp in sorted(sdir.glob("*.bmp")):
            png = bmp_to_png(bmp, out_dir / f"route_{bmp.stem}.png")
            im_st = analyze_image(png)
            ok = im_st["mean_luma"] >= 10.0 and im_st["std_luma"] >= 8.0 and im_st["magenta_pct"] <= 1.0
            if not ok:
                failures.append(f"route shot {bmp.name} failed pixel check: {im_st}")
            sheet_items.append((f"Vita route {bmp.stem} L={im_st['mean_luma']:.0f} S={im_st['std_luma']:.0f}", png))

    # 2. Matched camera capture.txt on physical Vita vs host osk-view CPU mirror
    matched_results = {}
    if OSK_VIEW.is_file():
        for idx, mv in enumerate(MATCHED_CAPTURE_VIEWS):
            nm = mv["name"]
            print(f"[visual-vita] Pass 2.{idx+1}: matched capture {nm} on physical Vita vs osk-view...", flush=True)
            cap_str = f"{mv['x']} {mv['y']} {mv['z']} {mv['yaw']} {mv['pitch']} {mv['hour']} {mv['weather_id']}\n"
            c_cmd = [
                sys.executable, "scripts/vita_usb.py", "run",
                "--file", f"capture.txt={cap_str}",
                "--file", "shots.txt=520",
                "--timeout", "5",
                "--tag", f"{tag}_{nm}",
            ]
            cr = subprocess.run(c_cmd, cwd=ROOT)
            v_png = None
            m_shots = sorted(SHOTS_ROOT.glob(f"*_{tag}_{nm}*"))
            if cr.returncode == 0 and m_shots:
                bmps = sorted(m_shots[-1].glob("shot_*.bmp"))
                if bmps:
                    v_png = bmp_to_png(bmps[-1], out_dir / f"{nm}_vita.png")
            # Render exact matching osk-view reference
            o_png = out_dir / f"{nm}_oskview.png"
            _, o_res = render_osk_view_scene({**mv, "min_luma": 10.0, "max_luma": 245.0, "min_std": 8.0}, o_png)
            entry = {"oskview": o_res}
            if v_png:
                v_st = analyze_image(v_png)
                diff = run_img_diff(o_png, v_png, out_dir / f"{nm}_diff.png")
                entry["vita_png"] = str(v_png)
                entry["vita_stats"] = v_st
                entry["vita_vs_oskview"] = diff
                sheet_items.append((f"{nm} VITA L={v_st['mean_luma']:.0f}", v_png))
                sheet_items.append((f"{nm} osk-view PSNR={diff.get('psnr', 0):.1f}", o_png))
                if v_st["mean_luma"] < 10.0 or v_st["std_luma"] < 8.0 or v_st["magenta_pct"] > 1.0:
                    failures.append(f"{nm}: Vita pixel check failed: {v_st}")
            else:
                failures.append(f"{nm}: no Vita screenshot captured")
            matched_results[nm] = entry

    # 3. Optional Vita menu visual tour via script.txt + autostart.txt=1 (skips title straight into Riverwood)
    menu_shots = []
    if args.vita_menus:
        print("[visual-vita] Pass 3: Vita UI menu visual capture (autostart + script.txt)...", flush=True)
        mscript = "\n".join([
            "wait 6.0", "shot",       # In-game HUD in Riverwood
            "wait 0.5", "press circle",     # Open Tween menu
            "wait 1.0", "shot",       # Tween menu
            "wait 0.5", "press right",      # Items / Inventory
            "wait 1.0", "shot",       # Inventory menu
            "wait 0.5", "press circle",     # Back
            "wait 0.5", "press left",       # Magic menu
            "wait 1.0", "shot",       # Magic menu
            "wait 0.5", "press circle",     # Back
            "wait 0.5", "press down",       # Map menu
            "wait 1.0", "shot",       # Map menu
            "wait 0.5", "press circle",     # Back
            "wait 0.5", "press start",      # Pause / Journal menu
            "wait 1.0", "shot",       # Journal menu
        ]) + "\n"
        m_cmd = [
            sys.executable, "scripts/vita_usb.py", "run",
            "--file", "autostart.txt=1",
            "--file", f"script.txt={mscript}",
            "--timeout", "5",
            "--tag", f"{tag}_menus",
        ]
        mr = subprocess.run(m_cmd, cwd=ROOT)
        ms_dirs = sorted(SHOTS_ROOT.glob(f"*_{tag}_menus*"))
        if mr.returncode == 0 and ms_dirs:
            for bmp in sorted(ms_dirs[-1].glob("shot_*.bmp")):
                png = bmp_to_png(bmp, out_dir / f"menu_{bmp.stem}.png")
                st = analyze_image(png)
                menu_shots.append({"file": str(png), "stats": st})
                sheet_items.append((f"Vita UI {bmp.stem} L={st['mean_luma']:.0f}", png))
                if st["mean_luma"] < 3.0 or st["std_luma"] < 5.0:
                    failures.append(f"menu shot {bmp.name} blank/collapsed: {st}")

    sheet_path = out_dir / "vita_visual_sheet.png"
    make_contact_sheet(sheet_items, sheet_path, cols=2)
    report = {
        "mode": "vita",
        "tag": tag,
        "ok": not failures,
        "failures": failures,
        "hardware_routes": hw_summary,
        "matched_captures": matched_results,
        "menu_shots": menu_shots,
        "contact_sheet": str(sheet_path),
    }
    (out_dir / "report.json").write_text(json.dumps(report, indent=2))

    print("\n=== Physical PS Vita Visual & Telemetry Summary ===")
    for rn, m in hw_summary.items():
        print(f"  {rn:24s} avg={m['avg_ms']:5.1f}ms ({m['fps']:4.1f} FPS) p95={m['p95_ms']:5.1f}ms draws={m['draws']:.0f} sync_io={m['sync_io']} alloc_fail={m['alloc_fail']}")
    for nm, mr in matched_results.items():
        d = mr.get("vita_vs_oskview", {})
        print(f"  {nm:24s} Vita vs osk-view: PSNR={d.get('psnr', 0):.2f} dB  SSIM={d.get('ssim', 0):.4f}  MAE={d.get('mae', 0):.2f}")
    if failures:
        print("FAILURES:")
        for f in failures:
            print(f"  - {f}")
    print(f"Vita visual report -> {out_dir}/report.json")
    print(f"Vita contact sheet -> {sheet_path}")
    return 0 if not failures else 1


def run_skyrim_match(args) -> int:
    """Capture a matched real PC Skyrim LE frame (via ~/Applications/Skyrim.app) and run 3-way diff."""
    if not SKYRIM_APP.is_file():
        print(f"[skyrim-match] ERROR: Real Skyrim.app not found at {SKYRIM_APP}", file=sys.stderr)
        return 2
    ts = datetime.now().strftime("%Y%m%d_%H%M%S")
    out_dir = Path(args.out) if args.out else (SHOTS_ROOT / f"skyrim_match_{ts}")
    out_dir.mkdir(parents=True, exist_ok=True)
    dump_dir = out_dir / "skyrim_dumps"
    dump_dir.mkdir(exist_ok=True)
    # Copy/prepare isolated muted user dir so real Skyrim runs 100% silently (0 sound) and headlessly
    src_user_dir = SHOTS_ROOT / "intro_compare_20261213" / "ref" / "user"
    user_dir = out_dir / "skyrim_user"
    if src_user_dir.is_dir():
        shutil.copytree(src_user_dir, user_dir, dirs_exist_ok=True)
    ini_dir = user_dir / "My Games" / "Skyrim"
    ini_dir.mkdir(parents=True, exist_ok=True)
    # Enforce 0 audio in both Skyrim.ini and SkyrimPrefs.ini
    sky_ini = ini_dir / "Skyrim.ini"
    ini_txt = sky_ini.read_text(errors="replace") if sky_ini.is_file() else ""
    if "[Audio]" not in ini_txt:
        ini_txt += "\n[Audio]\nbEnableAudio=0\n"
    elif "bEnableAudio=" in ini_txt:
        ini_txt = re.sub(r"bEnableAudio\s*=\s*\d+", "bEnableAudio=0", ini_txt)
    else:
        ini_txt = ini_txt.replace("[Audio]", "[Audio]\nbEnableAudio=0", 1)
    sky_ini.write_text(ini_txt)
    prefs_ini = ini_dir / "SkyrimPrefs.ini"
    p_txt = prefs_ini.read_text(errors="replace") if prefs_ini.is_file() else ""
    if "[AudioMenu]" not in p_txt:
        p_txt += "\n[AudioMenu]\nfAudioMasterVolume=0.0000\n"
    elif "fAudioMasterVolume=" in p_txt:
        p_txt = re.sub(r"fAudioMasterVolume\s*=\s*[0-9.]+", "fAudioMasterVolume=0.0000", p_txt)
    else:
        p_txt = p_txt.replace("[AudioMenu]", "[AudioMenu]\nfAudioMasterVolume=0.0000", 1)
    prefs_ini.write_text(p_txt)

    # Boot straight into the matched cell's Skyrim.esm COCMarkerHeading (deterministic, no console input needed).
    mv = MATCHED_CAPTURE_VIEWS[0]
    starting_cell = mv.get("starting_cell", "Riverwood")
    if "[General]" not in ini_txt:
        ini_txt += "\n[General]\n"
    for key, val in [
        ("sIntroSequence", ""),
        ("sStartingCell", starting_cell),
    ]:
        if re.search(rf"^{key}\s*=", ini_txt, flags=re.M):
            ini_txt = re.sub(rf"^{key}\s*=.*", f"{key}={val}", ini_txt, flags=re.M)
        else:
            ini_txt = ini_txt.replace("[General]", f"[General]\n{key}={val}", 1)
    sky_ini.write_text(ini_txt)

    # FNV_INPUT_SCRIPT: wait until Riverwood finishes loading (~frame 360) and settles, then quit cleanly.
    mp4_path = out_dir / "skyrim_match.mp4"
    script_path = out_dir / "match.script"
    script_path.write_text("450 quit\n")
    env = dict(
        os.environ,
        SKYRIM_USER_DIR=str(user_dir),
        SKYRIM_SKIP_LAUNCHER="1",
        FNV_HEADLESS="1",
        FNV_STDERR="1",
        SKYRIM_OUTPUT_WIDTH="960",
        SKYRIM_OUTPUT_HEIGHT="544",
        SKYRIM_RENDER_SCALE="100",
        SKYRIM_UPSCALER="bilinear",
        SKYRIM_AA="0",
        SKYRIM_SHARPNESS="0",
        FNV_DUMP_DIR=str(dump_dir),
        FNV_DUMP_FRAMES="300,450",
        FNV_RECORD=str(mp4_path),
        FNV_RECORD_SIZE="960x544",
        FNV_INPUT_SCRIPT=str(script_path),
        FNV_QUIT_AFTER="45",
    )
    print(f"[skyrim-match] Launching real Skyrim LE HEADLESS & MUTED ({SKYRIM_APP}) at 960x544...", flush=True)
    log_path = out_dir / "skyrim_run.log"
    with open(log_path, "w") as lf:
        r = subprocess.run([str(SKYRIM_APP)], cwd=str(out_dir), env=env, stdout=lf, stderr=subprocess.STDOUT, timeout=120)
    print(f"[skyrim-match] Skyrim.app exited {r.returncode}; dumps={sorted(p.name for p in dump_dir.iterdir())}; mp4={mp4_path.stat().st_size if mp4_path.is_file() else 0}B")

    # Compare dumped frame (or extracted late frame from FNV_RECORD mp4) against osk-view & Vita
    dumps = sorted(list(dump_dir.glob("*.png")) + list(dump_dir.glob("*.bmp")))
    if not dumps and mp4_path.is_file() and mp4_path.stat().st_size > 4096:
        ext_png = dump_dir / "recorded_last.png"
        # Extract a settled frame ~1s before the end of the recording
        subprocess.run(
            ["ffmpeg", "-y", "-sseof", "-1.0", "-i", str(mp4_path), "-frames:v", "1", str(ext_png)],
            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
        )
        if ext_png.is_file():
            dumps = [ext_png]
    if not dumps:
        print(f"[skyrim-match] No frame dumped or recorded; check {log_path}")
        return 1
    sky_png = out_dir / f"{mv['name']}_skyrim.png"
    bmp_to_png(dumps[-1], sky_png)
    osk_png = out_dir / f"{mv['name']}_oskview.png"
    render_osk_view_scene({**mv, "min_luma": 10.0, "max_luma": 245.0, "min_std": 8.0}, osk_png)
    d_osk = run_img_diff(sky_png, osk_png, out_dir / f"{mv['name']}_skyrim_vs_oskview.png")

    items = [
        (f"Real PC Skyrim LE ({mv['name']})", sky_png),
        (f"Host osk-view PSNR={d_osk.get('psnr', 0):.1f}", osk_png),
    ]
    # Also include latest Vita capture of the same viewpoint if available
    vita_caps = sorted(SHOTS_ROOT.glob(f"visual_vita_*/{mv['name']}_vita.png"))
    d_vita = None
    if vita_caps:
        vp = vita_caps[-1]
        d_vita = run_img_diff(sky_png, vp, out_dir / f"{mv['name']}_skyrim_vs_vita.png")
        items.append((f"Physical PS Vita PSNR={d_vita.get('psnr', 0):.1f}", vp))

    sheet = out_dir / "skyrim_3way_sheet.png"
    make_contact_sheet(items, sheet, cols=len(items))
    rep = {"scene": mv, "skyrim_vs_oskview": d_osk, "skyrim_vs_vita": d_vita, "sheet": str(sheet)}
    (out_dir / "report.json").write_text(json.dumps(rep, indent=2))
    print(f"[skyrim-match] Real Skyrim vs osk-view: PSNR={d_osk.get('psnr', 0):.2f} dB  SSIM={d_osk.get('ssim', 0):.4f}")
    if d_vita:
        print(f"[skyrim-match] Real Skyrim vs Physical Vita: PSNR={d_vita.get('psnr', 0):.2f} dB  SSIM={d_vita.get('ssim', 0):.4f}")
    print(f"[skyrim-match] Contact sheet -> {sheet}")
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--mode", choices=["host", "vita", "skyrim-match"], required=True)
    ap.add_argument("--out", help="Output directory (defaults under ~/OpenSK-Vita-shots/)")
    ap.add_argument("--tag", help="Tag for Vita runs")
    ap.add_argument("--no-build", action="store_true", help="Skip cmake build step")
    ap.add_argument("--vita-menus", action="store_true", help="Include Vita UI script.txt visual pass")
    ap.add_argument("--update-baseline", action="store_true", help="Save current host visual frames as baselines")
    ap.add_argument("--min-psnr", type=float, default=32.0, help="Minimum PSNR dB vs baseline (default 32.0)")
    ap.add_argument("--min-ssim", type=float, default=0.96, help="Minimum SSIM vs baseline (default 0.96)")
    args = ap.parse_args()

    if args.mode == "host":
        return run_host_visual(args)
    if args.mode == "vita":
        return run_vita_visual(args)
    return run_skyrim_match(args)


if __name__ == "__main__":
    sys.exit(main())
