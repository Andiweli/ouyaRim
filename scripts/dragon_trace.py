#!/usr/bin/env python3
"""Reads the flight of a dragon out of a game log and says whether it glitches (issue #18: Alduin over Helgen).

  OSK_DRAGON_TRACE=1 osk-sim ... > run.log        on the Vita: the trigger file dragon_trace.txt (docs/VITA_AUTOMATION.md)
  scripts/dragon_trace.py run.log [--ref 00032db7] [-v]

Looks, five times a second, for a dragon that
  hangs      in the air without moving for over a second, when its package has it fly somewhere (not: hover, shout, wait)
  spins      on the spot: turns by more than half a circle in two seconds while it goes nowhere
  jumps      farther than it can fly
  is gone    for over a second: was there, and is there again later
-v: what it did, package by package. Exit code 1 when there is any of it.
"""
import argparse
import math
import re
import sys

N = r"(-?[\d.]+)"
ACTOR = re.compile(rf"dtrace (\w+) t {N} at {N} {N} {N} head {N} lean {N} {N} speed {N} goal {N} {N} {N} dir (\d+) fly (\d+) {N} "
                   rf"perch (\d+) st (\d+) clip (-?\d+) w {N} walk {N} run {N} seen (\d+) player {N} {N} {N}")
PACKAGE = re.compile(r"dpkg (\w+) pkg (\w+) leaf (\d+) proc (\d+) kind (\d+) done (\d+)")
STAGE = re.compile(r"TRACE\s+[\d.]+ stage (\w+) (\d+)\s*$")
HANGS_IN = {14, 15, 21, 28}  # HoldPosition, Wait, Shout, Hover: it may stay where it is
FASTEST = 5000.0         # units per second


def wrap(a):
    return (a + math.pi) % (2 * math.pi) - math.pi


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("log")
    ap.add_argument("--ref", default="00032db7")
    ap.add_argument("-v", action="store_true")
    a = ap.parse_args()
    rows, pkg, stage = [], ("?", 0, 0, 0), ""
    for line in open(a.log, errors="replace"):
        m = STAGE.search(line)
        if m:
            stage = f"{m[1]} {m[2]}"
        m = PACKAGE.search(line)
        if m and m[1].lower() == a.ref:
            pkg = (m[2], int(m[3]), int(m[4]), int(m[6]))
        m = ACTOR.search(line)
        if m and m[1].lower() == a.ref:
            p = tuple(float(m[i]) for i in (3, 4, 5))
            pl = tuple(float(m[i]) for i in (23, 24, 25))
            rows.append(dict(t=float(m[2]), p=p, h=float(m[6]), fly=int(m[14]), clip=int(m[18]), seen=int(m[22]), far=math.dist(p, pl), pkg=pkg,
                             stage=stage, st=int(m[17])))
    if not rows:
        sys.exit(f"{a.log}: no trace of {a.ref} (OSK_DRAGON_TRACE)")
    bad, still, shown = [], 0.0, None
    flew = 0.0
    for i in range(1, len(rows)):
        r, q = rows[i], rows[i - 1]
        dt, d = r["t"] - q["t"], math.dist(r["p"], q["p"])
        where = f"t {r['t']:.1f} at {r['p'][0]:.0f} {r['p'][1]:.0f} {r['p'][2]:.0f}, package {r['pkg'][0]} leaf {r['pkg'][1]} proc {r['pkg'][2]}, {r['stage']}"
        flew += d
        if dt > 1.0:
            bad.append(f"gone for {dt:.1f} s until {where}")
            still = 0.0
            continue
        if d > FASTEST * max(dt, 0.2):
            bad.append(f"jumps {d:.0f} units in {dt:.2f} s: {where}")
        air = r["fly"] in (1, 2, 4)
        was, still = still, still + dt if air and d < 8.0 and (r["pkg"][2] not in HANGS_IN or r["pkg"][3]) else 0.0
        if was <= 1.0 < still:
            bad.append(f"hangs in the air: {where}")
        j = i
        turn = 0.0
        while j > 0 and r["t"] - rows[j - 1]["t"] <= 2.0:
            turn += abs(wrap(rows[j]["h"] - rows[j - 1]["h"]))
            j -= 1
        if air and turn > math.pi and max(math.dist(r["p"], rows[k]["p"]) for k in range(j, i + 1)) < 400.0 and not (bad and bad[-1].startswith("spins")):
            bad.append(f"spins ({turn:.1f} rad in 2 s): {where}")
        if a.v and (r["pkg"], r["fly"]) != shown:
            shown = (r["pkg"], r["fly"])
            print(f"  {where}, fly {r['fly']} clip {r['clip']}, {r['far']:.0f} from the player{', seen' if r['seen'] else ''}")
    seen = 100 * sum(r["seen"] for r in rows) / len(rows)
    print(f"{a.log}: {a.ref} for {rows[-1]['t'] - rows[0]['t']:.0f} s, {flew:.0f} units flown, in view {seen:.0f}% of it: "
          + (f"{len(bad)} glitches" if bad else "no glitches"))
    for b in bad:
        print("  " + b)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
