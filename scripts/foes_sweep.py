#!/usr/bin/env python3
"""Puts one of every kind of foe before the player in the running game: does it fight, reach him, take his blows and die?

  scripts/foes_sweep.py --exe build/host/tests/world_sweep [--data DIR] [--save FILE] [--out DIR] [--only 0001BCD8,..] [--all]

Kinds: the NPC_ records with an aggression, one of those whose editor ids differ only in numbers, race and sex. One line for each that
does not fight though its record has it attack, never hurts him, cannot be struck, does not die or lies above the ground.
"""
import argparse, os, re, struct, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from things_sweep import ESM, records

RACES = "Imperial|Nord|Breton|Redguard|HighElf|WoodElf|DarkElf|Orc|Khajiit|Argonian|Elder|Male|Female"


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--exe", default="build/host/tests/world_sweep")
    ap.add_argument("--data", default=str(Path.home() / "OpenSK-Vita-data"))
    ap.add_argument("--esm", default=str(ESM))
    ap.add_argument("--save", default="")
    ap.add_argument("--out", default="")
    ap.add_argument("--only", default="")
    ap.add_argument("--jobs", type=int, default=4)
    ap.add_argument("--at", default="M 0000003C 5000 -5000 -1e30 0 Tundra", help="where: a line of world_sweep's places")
    ap.add_argument("--all", action="store_true", help="say what every one did")
    a = ap.parse_args()
    out = Path(a.out or tempfile.mkdtemp(prefix="foes_"))
    out.mkdir(parents=True, exist_ok=True)
    ed, kinds = {}, {}
    for _, form, fl, fs in records(a.esm, (b"NPC_",)):
        d = dict(fs)
        ed[form] = d.get(b"EDID", b"?").split(b"\0")[0].decode()
        if d[b"AIDT"][0] == 0 or fl & 4: continue
        kinds.setdefault(re.sub(r"\d+|(%s)+[MF]?\d*$|[MF]\d*$" % RACES, "", ed[form]), form)
    only = {int(x, 16) for x in a.only.split(",") if x}
    lst = [f"{f:08X}\n" for f in (sorted(only) if only else kinds.values())]
    (out / "places.txt").write_text(a.at + "\n")

    def run(j, todo, turn):
        """starts again behind one that brought the game down"""
        rows, n = {}, 0
        while todo:
            (out / f"foes{turn}{j}.txt").write_text("".join(todo))
            cmd = [a.exe, "--data", a.data.rstrip("/") + "/", "--places", str(out / "places.txt")] + (["--save", a.save] if a.save else [])
            with open(out / f"log{turn}{j}_{n}.txt", "w") as log:
                code = subprocess.run(cmd, stdout=log, stderr=subprocess.STDOUT, env=dict(os.environ, OSK_SWEEP_FOES=str(out / f"foes{turn}{j}.txt"))).returncode
            begun = 0
            for l in open(out / f"log{turn}{j}_{n}.txt", errors="replace"):
                if l.startswith("  foe "): begun += 1
                elif l.startswith("FOE"): rows[l.split("\t")[1]] = l.rstrip("\n").split("\t")
            if code == 0 or not begun: break
            rows[todo[begun - 1].strip()] = ["FOE", todo[begun - 1].strip(), f"the game ended with {code}, log{turn}{j}_{n}.txt"]
            todo, n = todo[begun:], n + 1
        return rows

    def go(todo, turn):
        with ThreadPoolExecutor(a.jobs) as ex:
            rows = {}
            for r in ex.map(lambda j: run(j, todo[j::a.jobs], turn), range(a.jobs)): rows.update(r)
        return rows

    def look(r):
        if len(r) < 11: return [r[2]]
        nature, fights, hurt, near, lost, took, died, up, undying = int(r[2]), *map(float, r[3:])
        say = []
        if nature and fights < 0: say.append("does not fight")
        elif nature and hurt < 0: say.append(f"never hurts him ({near:.0f} units at the nearest)")
        if took <= 0: say.append("his blows take nothing")
        if not died and not undying: say.append("does not die of them")
        if up > 60: say.append(f"lies {up:.0f} above the ground")
        return say
    rows = go(lst, 1)
    for turn in (2, 3):
        again = [f + "\n" for f, r in rows.items() if look(r)]
        if a.all or not again: break
        rows.update(go(again, turn))
    bad = 0
    for f, r in sorted(rows.items(), key=lambda x: ed.get(int(x[0], 16), "")):
        say = look(r)
        if not say and not a.all: continue
        bad += 1
        print(f"{f} {ed.get(int(f, 16), '?')}: {'; '.join(say)}   | {' '.join(r[2:])}")
    print(f"{bad} to look at of {len(rows)} (asked for {len(lst)}); logs in {out}")


if __name__ == "__main__":
    main()
