#!/usr/bin/env python3
"""Casts every spell a tome teaches, every power, scroll and shout of the game in the running game and compares what comes of
it with its record.

  scripts/spells_sweep.py --exe build/host/tests/world_sweep [--data DIR] [--save FILE] [--out DIR] [--only 00012FCD,..] [--all]

One line for each that was not cast, cost no magicka, or left an effect of its record out (its actor value did not move, and
nothing of it is on the caster or on the bandit before him).
"""
import argparse, os, re, struct, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from things_sweep import ESM, ROOT, effects, records

ARCH = {0: "value", 1: "script", 2: "dispel", 3: "cure disease", 4: "absorb", 5: "two values", 6: "calm", 7: "demoralize", 8: "frenzy", 9: "disarm",
        10: "command", 11: "invisibility", 12: "light", 13: "darkness", 14: "night eye", 15: "lock", 16: "open", 17: "bound weapon", 18: "summon", 19: "detect life",
        20: "telekinesis", 21: "paralysis", 22: "reanimate", 23: "soul trap", 24: "turn undead", 25: "guide", 26: "feed", 27: "cure paralysis", 28: "cure addiction",
        29: "cure poison", 30: "concussion", 31: "value and parts", 32: "accumulate", 33: "stagger", 34: "peak", 35: "cloak", 36: "werewolf", 37: "slow time",
        38: "rally", 39: "enhance weapon", 40: "hazard", 41: "etherealize", 42: "banish", 43: "place", 44: "disguise", 45: "grab", 46: "vampire lord"}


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
    ap.add_argument("--kinds", default="SCVEPT", help="S spells and powers, C scrolls, V shouts, E enchanted weapons, P poisons, T staffs")
    ap.add_argument("--all", action="store_true", help="say what every spell did")
    a = ap.parse_args()
    out = Path(a.out or tempfile.mkdtemp(prefix="spells_"))
    out.mkdir(parents=True, exist_ok=True)
    mgef, spel, todo, taught, ench, weap = {}, {}, {}, set(), {}, []
    for t, form, fl, fs in records(a.esm, (b"MGEF", b"SPEL", b"SCRL", b"SHOU", b"BOOK", b"ENCH", b"ALCH", b"WEAP")):
        d = dict(fs)
        ed = d.get(b"EDID", b"").split(b"\0")[0].decode()
        if t == b"MGEF":
            x = d[b"DATA"]
            arch, av = struct.unpack_from("<Ii", x, 64)
            mgef[form] = dict(flags=struct.unpack_from("<I", x)[0], arch=arch, av=av, edid=ed, av2=struct.unpack_from("<i", x, 88)[0], delivery=struct.unpack_from("<I", x, 84)[0], cond=b"CTDA" in d)
        elif t == b"SPEL":
            cost, _, kind, charge, cast, deliver = struct.unpack_from("<IIIfII", d[b"SPIT"])
            spel[form] = (ed, effects(fs), kind, cost, cast, deliver)
            if kind in (2, 3) and d.get(b"FULL"): todo[form] = "S"
        elif t == b"SCRL":
            cost, _, kind, charge, cast, deliver = struct.unpack_from("<IIIfII", d[b"SPIT"])
            spel[form] = (ed, effects(fs), 13, 0, cast, deliver)
            todo[form] = "C"
        elif t == b"SHOU" and b"FULL" in d:
            words = [struct.unpack("<IIf", v) for k, v in fs if k == b"SNAM"]
            if words and words[-1][1] and words[0][0] not in (0, 0x252C3, 0xFF8D7): todo[form], spel[form] = "V", (ed, words[-1][1], 11, 0, 0, 0)
        elif t == b"ENCH": ench[form] = (effects(fs), *struct.unpack_from("<I", d[b"ENIT"], 8), *struct.unpack_from("<I", d[b"ENIT"], 16))
        elif t == b"ALCH" and struct.unpack_from("<I", d[b"ENIT"], 4)[0] & 0x20000: todo[form], spel[form] = "P", (ed, effects(fs), 5, 0, 1, 1)
        elif t == b"WEAP" and b"EITM" in d and not fl & 4: weap.append((form, ed, struct.unpack("<I", d[b"EITM"])[0], d[b"DNAM"][0]))
        elif t == b"BOOK" and d[b"DATA"][0] & 4: taught.add(struct.unpack_from("<I", d[b"DATA"], 4)[0])
    for f in taught:
        if f in spel: todo[f] = "S"
    seen = set()
    for f, ed, e, anim in weap:  # one of each enchantment
        if e not in ench or (e, anim == 8) in seen: continue
        seen.add((e, anim == 8))
        todo[f], spel[f] = "T" if anim == 8 else "E", (ed, ench[e][0], 6, 0, *ench[e][1:])
    only = {int(x, 16) for x in a.only.split(",") if x}
    beast = lambda f: bool(re.search("Werewolf|Vampire|Polymorph", spel[f][0]))  # (they change him: last)
    lst = [f"{todo[f]} {f:08X}\n" for f in sorted(todo, key=beast) if (f in only if only else todo[f] in a.kinds)]
    (out / "places.txt").write_text(a.at + "\n")

    def go(todo, turn):
        """-> rows by form, and what the log says has reached somebody in each one's time"""
        def run(j):
            (out / f"spells{turn}{j}.txt").write_text("".join(todo[j::a.jobs]))
            cmd = [a.exe, "--data", a.data.rstrip("/") + "/", "--places", str(out / "places.txt")] + (["--save", a.save] if a.save else [])
            with open(out / f"log{turn}{j}.txt", "w") as log:
                return subprocess.run(cmd, stdout=log, stderr=subprocess.STDOUT, env=dict(os.environ, OSK_SWEEP_SPELLS=str(out / f"spells{turn}{j}.txt"), OSK_SHOUT_WORDS="3")).returncode
        with ThreadPoolExecutor(a.jobs) as ex: codes = list(ex.map(run, range(a.jobs)))
        if any(codes): print("exit", codes)
        rows, struck = {}, {}
        for j in range(a.jobs):
            now = set()
            for l in open(out / f"log{turn}{j}.txt", errors="replace"):
                if l.startswith("  casts "): now = struck.setdefault(l.split()[2], set())
                elif l.startswith("SPELL"): rows[l.split("\t")[2]] = l.rstrip("\n").split("\t")
                elif m := re.search(r"hit by (\w{8}) \(mgef (\w{8})", l): now.add(m[2])
        return rows, struck
    names = re.findall(r'"(\w+)"', re.search(r"osk_av_names\[OSK_AV_NAMED_COUNT\] = \{(.*?)\};", (ROOT / "shared/include/osk/actor_values.h").read_text(), re.S)[1])

    def look(row, struck):
        _, k, form, what, drawn, me, foe, on_me, on_foe = row
        f = int(form, 16)
        ed, eff, kind, cost, cast, deliver = spel[f]
        if k == "V": _, eff, _, _, cast, deliver = spel[eff]
        say = []
        if not int(what[5:13], 16): return []  # (not his to take up)
        if "casts 0" in what and k not in "EP": say.append("NOT CAST")
        if k == "S" and kind == 0 and cost and float(drawn) < .1 * cost: say.append(f"cost {drawn} of {cost}")
        span = [{m[0]: (float(m[1]), float(m[2])) for m in re.findall(r"(\w+?)([+-][\d.]+)/([+-][\d.]+)", t)} for t in (me, foe)]
        on = [dict(re.findall(r"(\w{8}) ([\d.]+) ", t)) for t in (on_me, on_foe)]
        for e, mag, dur, c in eff:
            g = mgef.get(e)
            if not g or ((c or g["cond"]) and not a.all): continue
            w = 0 if g["delivery"] == 0 else 1
            line = f"{g['edid']} ({ARCH.get(g['arch'], g['arch'])}{' ' + names[g['av']] if 0 <= g['av'] < len(names) else ''} {'-' if g['flags'] & 4 else ''}{mag:g}, {dur} s{', conditions' if c else ''})"
            key = f"{e:08X}"
            seen = key in on[w] or key.lower() in struck.get(form, ())
            if g["arch"] in (0, 5, 31, 34) and 0 <= g["av"] < len(names) and mag:
                got = span[w].get(names[g["av"]], (0., 0.))[0 if g["flags"] & 4 else 1]
                if k in "EP":
                    if not seen: say.append(line)
                elif abs(got) < .25 * mag: say.append(f"{line} got {got:+g}")
                elif g["flags"] & 2 and abs(abs(got) - mag) > .02 * mag + .02: say.append(f"{line} strength {got:+g}")
            elif g["arch"] not in (33, 40, 43, 25) and not seen and not (g["arch"] == 18 and "summon" in what): say.append(line)
        return say

    rows, struck = go(lst, 1)
    for turn in (2, 3):  # (he can miss: only what is left out every time counts)
        again = [f"{r[1]} {f}\n" for f, r in rows.items() if look(r, struck)]
        if a.all or not again: break
        r2, s2 = go(again, turn)
        rows.update(r2)
        for f, s in s2.items(): struck[f] |= s
    bad = 0
    for form, r in sorted(rows.items(), key=lambda x: (x[1][1], spel[int(x[0], 16)][0])):
        say = look(r, struck)
        if not say and not a.all: continue
        bad += 1
        print(f"{r[1]} {form} {spel[int(form, 16)][0]}: {'; '.join(say)}   | {r[3]} | {r[4]} | me {r[5]} | him {r[6]} | {r[7]} | {r[8]}")
    print(f"{bad} to look at of {len(rows)} (asked for {len(lst)}); logs in {out}")


if __name__ == "__main__":
    main()
