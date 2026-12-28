#!/usr/bin/env python3
"""Reads the log of a run of the script word `models` (every model of the data through the Vita's renderer) and names what it
found; exit 1 when there is anything.

  scripts/vita_usb.py run --eboot --file autostart.txt=1 --file script.txt="$(printf 'limit 900\\nwait 3\\nload SAVE\\nmodels\\nquit')" --timeout 20 ...
  scripts/vita_models.py --log bench/hardware/RUN/log.txt --data DIR"""
import argparse, collections, glob, os, re, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import look_audit as L


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("--log", required=True)
    a.add_argument("--data", required=True)
    a.add_argument("--all", action="store_true")
    o = a.parse_args()
    names = {}
    for p in glob.glob(os.path.join(o.data, "*.osk")):
        d, t, nm = L.toc(p)
        for e in t[t["type"] == L.MESH]:
            names[int(e["key"])] = f"{os.path.basename(p)}: {L.name_of(nm, int(e['name']))}"
    kinds, done = collections.defaultdict(list), None
    for line in open(o.log, errors="replace"):
        m = re.search(r"models: ([0-9a-f]{16}) (.*)", line)
        if m:
            for part in m.group(2).replace("(solid) ", "").split("; "):
                kinds[re.sub(r"^\d+: ", "", part)].append(names.get(int(m.group(1), 16), m.group(1)))
        elif re.search(r"models: (PROGRAM|NO ROOM)", line):
            kinds[line.split("models: ", 1)[1].strip()].append("")
        elif re.search(r"models: \d+ looked at", line):
            done = line.split("models: ", 1)[1].strip()
    for k, v in sorted(kinds.items(), key=lambda t: -len(t[1])):
        v = sorted(set(v))
        print(f"{k}: {len(v)}")
        for x in v[:None if o.all else 8]:
            if x:
                print("   ", x)
    print(done or "NOT FINISHED")
    return 1 if kinds or not done else 0


if __name__ == "__main__":
    sys.exit(main())
