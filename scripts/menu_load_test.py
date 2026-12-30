#!/usr/bin/env python3
"""How long the map, a lock and a book take to be there, in the busiest places, with the Vita's graphics memory.

1.3.0 let the models a menu shows wait for room behind the world's own textures: in a town the map stayed half white and the lock did
not come at all. The simulator (osk-sim) runs here with the pools and budgets of a real Vita; every place is a run of its own.
Fails when something is not there, not whole, or late. Needs the converted data (OSK_DATA); without it the test is skipped (77)."""
import argparse
import os
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

POOLS, BUDGETS = "80 96 12", "30 53 3"  # main_vita.c's budgets line: MB of textures and meshes, and what is left for the rest
PLACES = {"Whiterun's gate": "1a26f 24500 -6500 -3200 270", "Whiterun's market": "1a26f 21500 -7500 -3400 90", "Windhelm": "1691d 134500 37000 -12250 0",
          "Markarth": "16d71 -178000 6000 -4000 0", "Riften": "16bb4 173500 -92500 11200 0", "Dragonsreach": "in 165a3 -448 -128 -320 0",
          "the plains": "3c 18500 -9000 -3000 330"}
WANT = {"meshes/interface/lockpicking/lockpickshiv01.nif": ("the lock", 1.5), "meshes/clutter/books/basicbook01.nif": ("a book", 1.5), "map": ("the map", 3.0)}


ROOM = {"": "m3", ", memory full": "m3 mem=0"}  # as it is played, and with so little that the world alone wants more than there is


def run(sim: Path, data: str, name: str, go: str, quality: str, seconds: float) -> list[str]:
    # twice: the second time with what the first left behind, and the world's textures back in between
    steps = "".join(f"want {w}\n" for w in WANT)
    script = f"limit 300\nwait 2\nconsole tgm\nconsole tai\ngo {go}\nwait 10\n{steps}wait 3\n{steps}quit\n"
    with tempfile.TemporaryDirectory() as d:
        (Path(d) / "s.txt").write_text(script)
        env = dict(os.environ, OSK_GPU_POOLS=POOLS, OSK_BUDGETS=BUDGETS, OSK_QUALITY=quality, OSK_SIM_SCRIPT=str(Path(d) / "s.txt"), OSK_VISUAL_TIMEOUT_S="0.05")
        try:
            log = subprocess.run([str(sim), "--data", data, "--frames", "100000", "--fast", "--audio-volume", "0"], cwd=d, env=env, timeout=seconds,
                                 stdout=subprocess.PIPE, stderr=subprocess.STDOUT, errors="replace").stdout
        except subprocess.TimeoutExpired:
            return [f"FAIL {name}: not over after {seconds:.0f} s"]
    said, out = re.findall(r"script: WANT (\S+): (there|NOT THERE) after ([\d.]+) s; (.*)", log), []
    if len(said) != 2 * len(WANT):
        return [f"FAIL {name}: {len(said)} of {2 * len(WANT)} answers\n" + "\n".join(log.splitlines()[-5:])]
    for i, (what, there, took, says) in enumerate(said):
        label, most = WANT[what]
        ok = there == "there" and float(took) <= most
        out.append(f"{'ok  ' if ok else 'FAIL'} {name}: {label} {there} after {took} s (at most {most:.1f}){' again' if i >= len(WANT) else ''}" + ("" if ok and "-v" not in sys.argv else f"\n     {says[:330]}"))
    return out


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("sim", type=Path)
    ap.add_argument("--data", default=os.environ.get("OSK_DATA", ""))
    ap.add_argument("--jobs", type=int, default=3)
    ap.add_argument("--timeout", type=float, default=240)
    ap.add_argument("-v", action="store_true", help="the state of the memory with each answer")
    a = ap.parse_args()
    if not a.data or not (Path(a.data) / "world.osk").exists() and not list(Path(a.data).glob("*.osk")):
        print("no converted data: skipped")
        return 77
    data = str(Path(a.data).resolve()) + "/"
    with ThreadPoolExecutor(a.jobs) as pool:
        lines = [x for r in pool.map(lambda p: run(a.sim.resolve(), data, *p, a.timeout),
                                       [(n + r, go, q) for r, q in ROOM.items() for n, go in PLACES.items()]) for x in r]
    print("\n".join(lines))
    return 1 if any(x.startswith("FAIL") for x in lines) else 0


if __name__ == "__main__":
    sys.exit(main())
