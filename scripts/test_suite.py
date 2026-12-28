#!/usr/bin/env python3
"""Unified, fast, tiered test & verification suite for OpenSK-Vita.

Tiers:
  --fast           Incremental host build + fast parallel unit/parity suite (~2-3s, excludes slow sim tests)
  --parity         Incremental host build + parity/RPG/quest/combat/magic/oskc suite (~1.5s)
  --full           Full host ctest suite (including real-slice sync_io_real & stream_readiness_real)
  --asan           Cached ASan+UBSan build & targeted memory-safety / parity sweep
  --skyrim-data    Cross-check converted ~/OpenSK-Vita-data paks against retail Skyrim.esm + Update.esm
  --visual-host    Parallel 8-scene osk-view visual regression test suite (~5-8s)
  --visual-vita    Fast 4-scene + matched-camera visual & hardware telemetry suite on USB PS Vita
  --vita-menus     Include Vita UI menu screenshot pass in --visual-vita
  --skyrim-match   Capture matched 960x544 real PC Skyrim LE frame (Skyrim.app) + 3-way img-diff
  --all            Run --fast + --skyrim-data + --visual-host (+ --visual-vita if Vita USB is attached)

Examples:
  python3 scripts/test_suite.py --fast
  python3 scripts/test_suite.py --fast --visual-host
  python3 scripts/test_suite.py --visual-vita --vita-menus --tag parity_hw
  python3 scripts/test_suite.py --all
"""
from __future__ import annotations

import argparse
import os
import struct
import subprocess
import sys
import time
import zlib
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(Path(__file__).resolve().parent))
import convert_all  # noqa: E402  (Steam lookup for macOS, Windows and Linux, and $SKYRIM_DATA)

SKY_DATA = Path(convert_all.default_data())
OSK_DATA = Path(os.environ.get("OSK_DATA", Path.home() / "OpenSK-Vita-data"))

ASAN_TARGETS = [
    "test_actor_shutdown",
    "test_actor_data",
    "test_combat",
    "test_magic",
    "test_papyrus_quest_parity",
    "test_rpg_data_parity",
    "test_magic_combat_parity",
    "test_audio_ui_save_parity",
    "test_ai_physics_stealth_crime_parity",
]


def run_step(name: str, cmd: list[str], cwd: Path = ROOT) -> tuple[bool, float]:
    print(f"\n=== [{name}] $ {' '.join(cmd)}", flush=True)
    t0 = time.monotonic()
    rc = subprocess.run(cmd, cwd=cwd).returncode
    dt = time.monotonic() - t0
    print(f"=== [{name}] {'PASS' if rc == 0 else f'FAIL (rc={rc})'} in {dt:.1f}s", flush=True)
    return rc == 0, dt


def vita_usb_present() -> bool:
    r = subprocess.run([sys.executable, "scripts/vita_usb.py", "status"], cwd=ROOT, capture_output=True, text=True)
    return r.returncode == 0


def check_skyrim_data() -> tuple[bool, float]:
    """Verify retail Skyrim.esm + Update.esm sanity and converted ~/OpenSK-Vita-data pak presence."""
    t0 = time.monotonic()
    print("\n=== [skyrim-data] Checking retail Skyrim LE data vs ~/OpenSK-Vita-data ===", flush=True)
    ok = True
    for esm in ("Skyrim.esm", "Update.esm"):
        p = SKY_DATA / esm
        if not p.is_file():
            print(f"FAIL: missing retail {p}")
            ok = False
    required_paks = [
        "records.osk", "world_tamriel.osk", "meshes.osk", "scripts.osk",
        "actors.osk", "actors_npc.osk", "anims.osk", "navmesh.osk", "ui_records.osk",
    ]
    for pak in required_paks:
        p = OSK_DATA / pak
        if not p.is_file() or p.stat().st_size < 1024:
            print(f"FAIL: missing/empty converted pak {p}")
            ok = False

    # Fast binary MGEF archetype count sanity check on Skyrim.esm + Update.esm (expect 957 winning MGEFs)
    if ok:
        mgef_win = {}
        for esm_name in ("Skyrim.esm", "Update.esm"):
            data = (SKY_DATA / esm_name).read_bytes()
            pos, n = 0, len(data)
            while pos + 24 <= n:
                tag = data[pos:pos+4]
                sz = struct.unpack_from("<I", data, pos + 4)[0]
                if tag == b"TES4":
                    pos += 24 + sz
                elif tag == b"GRUP":
                    if data[pos+8:pos+12] == b"MGEF":
                        end, p = pos + sz, pos + 24
                        while p + 24 <= end:
                            rt = data[p:p+4]
                            rsz, rflags, rfid = struct.unpack_from("<III", data, p + 4)
                            body = data[p+24:p+24+rsz]
                            p += 24 + rsz
                            if rt != b"MGEF":
                                continue
                            if rflags & 0x00040000:
                                body = zlib.decompress(body[4:])
                            sp = 0
                            while sp + 6 <= len(body):
                                st = body[sp:sp+4]
                                ssz = struct.unpack_from("<H", body, sp + 4)[0]
                                sb = body[sp+6:sp+6+ssz]
                                sp += 6 + ssz
                                if st == b"DATA" and len(sb) >= 68:
                                    mgef_win[rfid] = struct.unpack_from("<I", sb, 64)[0]
                                    break
                    pos += sz
                else:
                    pos += 24 + sz
        c = Counter(mgef_win.values())
        print(f"  Retail Skyrim.esm+Update.esm: {len(mgef_win)} winning MGEFs across {len(c)} archetypes (ARCH00={c[0]}, ARCH34={c[34]}, ARCH01={c[1]}, ARCH05={c[5]})")
        if len(mgef_win) != 957:
            print(f"FAIL: expected 957 winning MGEFs, got {len(mgef_win)}")
            ok = False
        print(f"  Converted data verified: all {len(required_paks)} core .osk paks present in {OSK_DATA}")
    dt = time.monotonic() - t0
    print(f"=== [skyrim-data] {'PASS' if ok else 'FAIL'} in {dt:.1f}s", flush=True)
    return ok, dt


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--fast", action="store_true")
    ap.add_argument("--parity", action="store_true")
    ap.add_argument("--full", action="store_true")
    ap.add_argument("--asan", action="store_true")
    ap.add_argument("--skyrim-data", action="store_true")
    ap.add_argument("--visual-host", action="store_true")
    ap.add_argument("--visual-vita", action="store_true")
    ap.add_argument("--vita-menus", action="store_true")
    ap.add_argument("--skyrim-match", action="store_true")
    ap.add_argument("--update-baseline", action="store_true")
    ap.add_argument("--no-build", action="store_true")
    ap.add_argument("--tag", default="")
    ap.add_argument("--all", action="store_true")
    args = ap.parse_args()

    if not any([args.fast, args.parity, args.full, args.asan, args.skyrim_data,
                args.visual_host, args.visual_vita, args.skyrim_match, args.all]):
        args.fast = True

    if args.all:
        args.fast = True
        args.skyrim_data = True
        args.visual_host = True
        if vita_usb_present():
            args.visual_vita = True

    summary: list[tuple[str, bool, float]] = []

    if args.fast or args.parity or args.full:
        if not args.no_build:
            if not (ROOT / "build" / "host" / "build.ninja").is_file():
                ok, dt = run_step("configure-host", ["cmake", "--preset", "host"])
                summary.append(("configure-host", ok, dt))
                if not ok:
                    return 1
            ok, dt = run_step("build-host", ["cmake", "--build", "--preset", "host"])
            summary.append(("build-host", ok, dt))
            if not ok:
                return 1
        if args.parity:
            ok, dt = run_step("ctest-parity", ["ctest", "--preset", "host-parity"])
            summary.append(("ctest-parity", ok, dt))
        if args.fast:
            ok, dt = run_step("ctest-fast", ["ctest", "--preset", "host-fast"])
            summary.append(("ctest-fast", ok, dt))
        if args.full:
            ok, dt = run_step("ctest-full", ["ctest", "--preset", "host"])
            summary.append(("ctest-full", ok, dt))

    if args.asan:
        if not (ROOT / "build" / "host-asan" / "build.ninja").is_file():
            ok, dt = run_step("configure-asan", ["cmake", "--preset", "host-asan"])
            summary.append(("configure-asan", ok, dt))
            if not ok:
                return 1
        ok, dt = run_step("build-asan", ["cmake", "--build", "--preset", "host-asan", "--target", *ASAN_TARGETS])
        summary.append(("build-asan", ok, dt))
        if ok:
            regex = "^(" + "|".join(ASAN_TARGETS) + ")$"
            ok, dt = run_step("ctest-asan", ["ctest", "--test-dir", "build/host-asan", "-R", regex, "--output-on-failure", "-j4"])
            summary.append(("ctest-asan", ok, dt))

    if args.skyrim_data:
        ok, dt = check_skyrim_data()
        summary.append(("skyrim-data", ok, dt))

    if args.visual_host:
        cmd = [sys.executable, "scripts/visual_test.py", "--mode", "host"]
        if args.update_baseline:
            cmd.append("--update-baseline")
        ok, dt = run_step("visual-host", cmd)
        summary.append(("visual-host", ok, dt))

    if args.visual_vita:
        cmd = [sys.executable, "scripts/visual_test.py", "--mode", "vita"]
        if args.no_build:
            cmd.append("--no-build")
        if args.vita_menus:
            cmd.append("--vita-menus")
        if args.tag:
            cmd += ["--tag", args.tag]
        ok, dt = run_step("visual-vita", cmd)
        summary.append(("visual-vita", ok, dt))

    if args.skyrim_match:
        cmd = [sys.executable, "scripts/visual_test.py", "--mode", "skyrim-match"]
        ok, dt = run_step("skyrim-match", cmd)
        summary.append(("skyrim-match", ok, dt))

    print("\n================ TEST SUITE SUMMARY ================")
    tot_t = 0.0
    all_ok = True
    for name, ok, dt in summary:
        tot_t += dt
        all_ok = all_ok and ok
        print(f"  {name:20s} {'PASS' if ok else 'FAIL':6s}  {dt:6.1f}s")
    print(f"  {'TOTAL':20s} {'PASS' if all_ok else 'FAIL':6s}  {tot_t:6.1f}s")
    return 0 if all_ok else 1


if __name__ == "__main__":
    sys.exit(main())
