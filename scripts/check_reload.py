#!/usr/bin/env python3
"""Loading after dying must give the game that a clean load gives, as in Skyrim.

  scripts/check_reload.py SAVE... [--data DIR] [--sim FILE] [--jobs 4] [--play 25] [--keep DIR]

Every save is loaded twice: into a new osk-sim, and into one that has first played it for a while (spells, a summoned
creature, things added, the test player walking and fighting), died and loaded it again. Two seconds later both write
down the journal, the compass' markers, health, magicka and stamina, and a save. A fault is any difference in the
journal and the markers, in what is carried, taken, looted or learnt, in the quests (stages, objectives, who fills their
aliases), in which references there are and whether they are enabled, and in health, magicka and stamina. Where people
walk and clocks of a fraction of a second may differ. Exit code 1 if a save has a fault.
"""
import argparse, concurrent.futures as cf, os, re, struct, subprocess, sys, tempfile

SAME = ("INVT", "WITM", "LOOT", "SKIL", "PERK", "CHGN")
PLAY = """wait 1
console player.addspell 00012fd0
console player.additem 0003eade 5
cast 0004dee8
cast 000204c3
cast 0005ad5f
hurt 30
bot 1
wait {play}
cast 000640b6
cast 0005ad5f
wait 1
bot 0
hurt 5000
limit 30
reload {save}
limit 1000000
"""
END = "wait 2\njournal\nav\nsave {out}.sav\nquit\n"


def chunks(path):
    d = open(path, "rb").read()
    at, r = 128, {}
    for _ in range(struct.unpack_from("<I", d, 12)[0]):
        tag, _ver, size, _crc = struct.unpack_from("<4sIII", d, at)
        r[tag.decode("latin1")] = d[at + 16:at + 16 + size]
        at += 16 + ((size + 3) & ~3)
    return r


def quests(b):
    """The QUST chunk as osk_quest_save writes it: the quests' states and the references with a state of their own."""
    at = 8

    def u():
        nonlocal at
        at += 4
        return struct.unpack_from("<I", b, at - 4)[0]
    u(), u(), u(), u(), u(), u()  # size, days (8 bytes), next made reference, the HUD's quest and objective
    q, refs = {}, {}
    for _ in range(u()):
        form, flags, stage = u(), u(), u()
        q[form] = dict(flags=flags, stage=stage, done=[u() for _ in range(u())], objectives=[(u(), u()) for _ in range(u())],
                       aliases=[(u(), u()) for _ in range(u())])
    for _ in range(u()):
        u(), u()  # globals
    for _ in range(u()):
        have = struct.unpack_from("<H", b, at)[0]
        at += 2
        v = [u() if have >> i & 1 else 0 for i in range(12)]
        refs[v[0]] = v[1] & 3  # disabled, deleted
    # (one that never ran and has reached nothing was only looked at, a moment earlier or later)
    q = {f: x for f, x in q.items() if x["flags"] & 1 or x["stage"] or x["done"] or any(s for _, s in x["objectives"]) or any(r for _, r in x["aliases"])}
    return q, {r: f for r, f in refs.items() if f}


def run(a, save, steps, out):
    with open(out + ".txt", "w") as f:
        f.write(steps + END.format(out=out))
    p = subprocess.run([a.sim, "--data", a.data, "--load", save, "--frames", "60000", "--fast", "--still", "--audio-volume", "0"],
                       env=dict(os.environ, OSK_SIM_SCRIPT=out + ".txt"), capture_output=True, text=True, errors="replace", timeout=600)
    log = p.stdout + p.stderr
    with open(out + ".log", "w") as f:
        f.write(log)
    said = sorted(re.sub(r" at -?\d+ -?\d+ -?\d+$", "", l) for l in log.splitlines() if l.startswith("journal:"))
    av = [re.sub(r"t=\S+ ", "", l) for l in log.splitlines() if l.startswith("HOST av")]
    return said, av[-1] if av else "", log


def near(x, y, i):
    """Two words that are the same, or running times (a shout's, an effect's) a few frames apart."""
    if x[i:i + 4] == y[i:i + 4]:
        return True
    if len(y) < i + 4:
        return False
    p, q = struct.unpack_from("<f", x, i)[0], struct.unpack_from("<f", y, i)[0]
    return 0.001 < abs(p) < 1e5 and abs(p - q) < 0.25


def check(a, save, i, keep):
    out = [os.path.join(keep, f"{i}_{k}") for k in ("clean", "died")]
    with cf.ThreadPoolExecutor(2) as ex:
        r = list(ex.map(lambda k: run(a, save, PLAY.format(play=a.play, save=save) if k else "", out[k]), (0, 1)))
    bad = []
    if not all(os.path.exists(o + ".sav") for o in out):
        return ["no save written: see " + keep]
    if "script: dead 1" not in r[1][2]:
        bad.append("the player did not die")
    elif "death over 1" not in r[1][2]:
        bad.append("dead, but the game did not ask for the last save")
    for l in sorted(set(r[0][0]) ^ set(r[1][0])):
        bad.append(("only after a clean load: " if l in r[0][0] else "only after dying: ") + l)
    n = [[float(x) for x in re.findall(r"\d+\.?\d*", x[1])] for x in r]
    if len(n[0]) != len(n[1]) or any(abs(x - y) > 1.5 for x, y in zip(*n)):
        bad.append(f"values: clean {r[0][1]} | died {r[1][1]}")
    c = [chunks(o + ".sav") for o in out]
    bad += [f"{t} differs" for t in SAME if c[0].get(t) != c[1].get(t)]
    m = [b"".join(c[k].get("MAGC", b"")[i:i + 4] for i in range(0, len(c[k].get("MAGC", b"")), 4)
                  if not near(c[0]["MAGC"], c[1].get("MAGC", b""), i)) for k in (0, 1)]
    if m[0] or m[1]:
        bad.append("MAGC differs")
    (q0, r0), (q1, r1), (began, _) = quests(c[0]["QUST"]), quests(c[1]["QUST"]), quests(chunks(save)["QUST"])
    made = struct.unpack_from("<I", chunks(save)["QUST"], 20)[0]  # the next reference a script makes
    for f in sorted(set(q0) | set(q1)):
        x, y = q0.get(f), q1.get(f)
        if x != y:
            what = [k for k in x if x[k] != y[k]] if x and y else ["there or not"]
            if what == ["aliases"] and not (f in began and began[f]["flags"] & 1):
                continue  # an encounter by the road that began after loading: whom one meets is by chance, each time
            bad.append(f"quest {f:08x}: " + ", ".join(f"{k} {x[k]} | {y[k]}"[:160] if x and y else k for k in what))
    odd = [f"{f:08x}" for f in sorted(set(r0) | set(r1)) if r0.get(f) != r1.get(f) and f < made]
    if odd:
        bad.append(f"{len(odd)} references disabled or deleted in one only: " + " ".join(odd[:8]))
    return bad


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("saves", nargs="+")
    p.add_argument("--data", default=os.environ.get("OSK_DATA", os.path.expanduser("~/OpenSK-Vita-data/")))
    p.add_argument("--sim", default="build/host/engine/app/osk-sim")
    p.add_argument("--jobs", type=int, default=4, help="saves at the same time (two osk-sim each)")
    p.add_argument("--play", type=int, default=25, help="seconds played before dying")
    p.add_argument("--keep", help="folder for the logs and saves (default: a temporary one)")
    a = p.parse_args()
    keep = a.keep or tempfile.mkdtemp(prefix="check_reload_")
    os.makedirs(keep, exist_ok=True)
    saves, faults = [os.path.abspath(s) for s in a.saves], 0
    with cf.ThreadPoolExecutor(a.jobs) as ex:
        for s, bad in zip(saves, ex.map(lambda t: check(a, t[1], t[0], keep), enumerate(saves))):
            print(f"{'FAULT' if bad else 'same '} {s}")
            for b in bad[:20]:
                print("      " + b)
            faults += bool(bad)
    print(f"{len(saves) - faults} of {len(saves)} the same ({keep})")
    return 1 if faults else 0


if __name__ == "__main__":
    sys.exit(main())
