#!/usr/bin/env python3
"""Which functions got slower between two versions (macOS): both simulators run the same script at once, `sample` looks at them, and the
time spent in every function of the game's thread is compared. The frames are the same number, so the numbers can be compared as they are.

  python3 scripts/profile_compare.py bench/tour/profile_riften.txt OLD_SIM OLD_DATA NEW_SIM NEW_DATA [--top 40]

Found all of 1.3's lost time within minutes, where the Vita only says in which part of the frame it is. It does not see what a cache
miss costs there, nor the graphics chip. Muted."""
import argparse
import collections
import os
import re
import subprocess
import sys
import tempfile
import time


def tree(path):
    whole, own, stack = collections.Counter(), collections.Counter(), []

    def leave(depth):
        while stack and stack[-1][0] >= depth:
            d, f, n, below, ours = stack.pop()
            if ours:
                own[f] += n - below

    for line in open(path, errors="replace"):
        if line.startswith("Total number"):
            break
        m = re.match(r"^([ +!:|]*)(\d+) (\S+)  \(in", line)
        if not m:
            continue
        depth, n, f = len(m[1]), int(m[2]), m[3]
        leave(depth)
        if stack:
            stack[-1][3] += n
        ours = f == "osk_app_frame" or bool(stack and stack[-1][4])
        if ours and all(s[1] != f for s in stack):
            whole[f] += n
        stack.append([depth, f, n, 0, ours])
    leave(-1)
    return whole, own


def run(tmp, name, sim, data, script):
    env = dict(os.environ, OSK_SIM_SCRIPT=script)
    log = open(os.path.join(tmp, name + ".log"), "w")
    p = subprocess.Popen([sim, "--data", os.path.join(data, ""), "--frames", "2000000", "--fast", "--audio-volume", "0"], stdout=log, stderr=log, env=env)
    return p, log.name, os.path.join(tmp, name + ".sample")


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    for k in ("script", "old_sim", "old_data", "new_sim", "new_data"):
        a.add_argument(k)
    a.add_argument("--top", type=int, default=40)
    o = a.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        runs = [run(tmp, "old", o.old_sim, o.old_data, o.script), run(tmp, "new", o.new_sim, o.new_data, o.script)]
        looks = []
        for p, log, out in runs:
            while "spin " not in open(log, errors="replace").read():  # there and loaded
                if p.poll() is not None:
                    sys.exit(f"{log} ended early:\n" + open(log, errors="replace").read()[-2000:])
                time.sleep(0.3)
            looks.append(subprocess.Popen(["sample", str(p.pid), "60", "1", "-file", out], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL))
        for s in looks:
            s.wait()
        for p, _, _ in runs:
            p.wait()
        (old, old_own), (new, new_own) = tree(runs[0][2]), tree(runs[1][2])
    a, b = old["osk_app_frame"], new["osk_app_frame"]
    print(f"the game's thread: {a} then, {b} now ({100 * (b - a) / max(a, 1):+.1f} %)")
    for title, x, y in (("with all they call", old, new), ("on their own", old_own, new_own)):
        print(f"\n{title}:\n{'more':>6}{'now':>7}{'then':>7}")
        for f in sorted(set(x) | set(y), key=lambda f: x[f] - y[f])[: o.top]:
            if y[f] > x[f]:
                print(f"{y[f] - x[f]:+6}{y[f]:7}{x[f]:7}  {f}")
    return 1 if b > a * 1.05 else 0


if __name__ == "__main__":
    sys.exit(main())
