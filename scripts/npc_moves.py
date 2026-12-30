#!/usr/bin/env python3
"""Do people go through walls and shut doors, or come back where they had gone from? Plays osk-sim and reads its audit.

  scripts/npc_moves.py SCRIPT... [--data DIR] [--sim FILE] [--load SAVE] [--near 3000] [--jobs 4]

Every SCRIPT is a player's script (OSK_SIM_SCRIPT: go, wait, look ..., ending in quit), played with OSK_MOVE_AUDIT at the
Vita's 60 steps a second. Told are, near the player: WALL (the whole width of a body through something), EDGE (a shoulder
through a corner), JUMP (moved further in a frame than one walks), and who CAME into the same place more than twice."""
import argparse, collections, concurrent.futures as cf, os, re, subprocess


def play(a, script):
    env = dict(os.environ, OSK_MOVE_AUDIT="1", OSK_QUALITY="m3", OSK_SIM_SCRIPT=os.path.abspath(script))
    cmd = [a.sim, "--data", a.data.rstrip("/") + "/", "--frames", "400000", "--fast", "--audio-volume", "0"]
    log = subprocess.run(cmd + (["--load", a.load] if a.load else []), env=env, capture_output=True, text=True, errors="replace").stdout
    n, came, seen = collections.Counter(), collections.Counter(), []
    for m in re.finditer(r"audit (\S+) (WALL|EDGE|JUMP|CAME) (\w{8}) (.*)", log):
        far = re.search(r"player (\d+)", m[4])
        if m[2] == "CAME":
            came[m[3]] += 1
        elif far and int(far[1]) <= a.near:
            n[m[2]] += 1
            seen.append(m[0])
    return n, {w: k for w, k in came.items() if k > 2}, seen


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("scripts", nargs="+")
    p.add_argument("--data", default=os.environ.get("OSK_DATA", os.path.expanduser("~/OpenSK-Vita-data-v24/")))
    p.add_argument("--sim", default="build/host/engine/app/osk-sim")
    p.add_argument("--load", help="a save to start from")
    p.add_argument("--near", type=int, default=3000)
    p.add_argument("--jobs", type=int, default=4)
    a = p.parse_args()
    with cf.ThreadPoolExecutor(a.jobs) as ex:
        for s, (n, came, seen) in zip(a.scripts, ex.map(lambda s: play(a, s), a.scripts)):
            print(f"{os.path.basename(s)}: {dict(n) or 'nothing'}" + "".join(f", {w} came {k} times" for w, k in came.items()))
            for l in seen[:12]:
                print("   " + l[:170])


if __name__ == "__main__":
    main()
