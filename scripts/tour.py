#!/usr/bin/env python3
"""The tour of 26 places on the Vita, against an earlier version: does the frame rate hold?

Each place is turned around once in nine seconds (bench/tour/performance.txt, visuals.txt), about eight minutes in all:

  python3 scripts/vita_usb.py run --eboot --file script.txt="$(cat bench/tour/performance.txt)" --file quality.txt=m3 \\
      --file autostart.txt=1 --tag tour --timeout 12
  python3 scripts/tour.py bench/hardware/engine_*_tour/log.txt [--against bench/tour/1.2.0.json] [--save NEW.json]

A frame is late from 18 ms (visuals: 36). Late frames come and go by a third from run to run (people fight, walk up, turn the
camera), so the time of the game's thread in each place is compared as well: it repeats to 2 %. Ends with 1 when something is
worse than the version compared with. Every release is held against 1.2.0; without the fourth core as well (--file core3.txt=7,
--against bench/tour/1.2.0_three_cores.json)."""
import argparse
import json
import re
import sys

PLACES = ("falkreath morthal dawnstar winterhold rorikstead dragonbridge ivarstead helgen karthwasten labyrinthian whiterun_out solitude_out "
          "bleakfalls riverwood forest ustengrav whiterun1 whiterun2 whiterun3 solitude riften1 riften2 windhelm1 windhelm2 markarth1 markarth2").split()
WAITS = ("rt_wait", "rt_idle")  # not work


def read(path):
    out, at, last = {}, -1, 1e9
    for line in open(path, errors="replace"):
        m = re.search(r"PACE +([\d.]+) s: (\d+) frames, [\d.]+ ms, worst ([\d.]+), (\d+) (?:late|over).*?; (\d+) draws", line)
        if m:
            t = float(m[1])
            if t <= last:
                at += 1
            last = t
            p = out.setdefault(PLACES[at] if at < len(PLACES) else f"place {at}", {"frames": 0, "late": 0, "worst": 0.0, "draws": 0, "zones": {}, "n": 0})
            p["frames"] += int(m[2])
            p["late"] += int(m[4])
            p["worst"] = max(p["worst"], float(m[3]))
            p["draws"] = max(p["draws"], int(m[5]))
            continue
        m = re.search(r"MEAN +[\d.]+ s:(.*)", line)
        if m and out and at >= 0:
            p = out[PLACES[at] if at < len(PLACES) else f"place {at}"]
            p["n"] += 1
            for k, v in re.findall(r"(\w+) ([\d.]+)", m[1]):
                p["zones"][k] = p["zones"].get(k, 0.0) + float(v)
    for p in out.values():
        n = p.pop("n")
        p["zones"] = {k: round(v / n, 3) for k, v in p["zones"].items()} if n else {}
    return out


def work(p):
    return sum(v for k, v in p["zones"].items() if k not in WAITS)


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("log")
    a.add_argument("--against")
    a.add_argument("--save")
    o = a.parse_args()
    now = read(o.log)
    if o.save:
        with open(o.save, "w") as f:
            json.dump(now, f, indent=0, sort_keys=True)
            f.write("\n")
    then = json.load(open(o.against)) if o.against else {}
    print(f"{'':14}{'late':>5}{'was':>5}  {'worst':>6}{'was':>6}  {'draws':>5}{'was':>5}  {'game ms':>7}{'was':>6}")
    bad = []
    for k, p in now.items():
        q = then.get(k)
        w, v = work(p), work(q) if q else 0.0
        note = ""
        if q and p["late"] > q["late"] + 15:
            note += "  MORE LATE"
        if q and v and w > v * 1.05 + 0.2:
            note += "  SLOWER: " + ", ".join(f"{z} +{p['zones'][z] - q['zones'].get(z, 0):.2f}" for z in sorted(p["zones"], key=lambda z: q["zones"].get(z, 0) - p["zones"][z])[:3])
        if note:
            bad.append(k)
        print(f"{k:14}{p['late']:5}{q['late'] if q else '':>5}  {p['worst']:6.1f}{q['worst'] if q else '':>6}  {p['draws']:5}{q['draws'] if q else '':>5}"
              f"  {w:7.2f}{f'{v:.2f}' if v else '':>6}{note}")
    late, was = sum(p["late"] for p in now.values()), sum(p["late"] for p in then.values())
    print(f"all {len(now)} places: {late} late" + (f", {was} then" if then else ""))
    if len(now) < len(PLACES):
        print("the tour is not complete")
        return 1
    if then and (late > was * 1.2 + 10 or bad):
        print("WORSE: " + (", ".join(bad) or "all in all") + " (once more, to be sure; then scripts/profile_compare.py says which function)")
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
