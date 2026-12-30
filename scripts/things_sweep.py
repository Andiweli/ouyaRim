#!/usr/bin/env python3
"""Drinks, eats and wears every such thing of the game in the running game, gives the player every ability, blessing and disease,
and compares what it does with its record.

  scripts/things_sweep.py --exe build/host/tests/world_sweep [--data DIR] [--esm Skyrim.esm] [--save FILE] [--out DIR] [--only 0003EADE,..]

One line for each effect of the record that did not come, came with another strength, or stayed when the thing was off.
"""
import argparse, collections, mmap, os, re, struct, subprocess, sys, tempfile, zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
ESM = Path.home() / "Library/Application Support/Steam/steamapps/common/Skyrim/Data/Skyrim.esm"


def records(path, kinds):
    f = open(path, "rb")
    m = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)
    o = 24 + struct.unpack_from("<I", m, 4)[0]
    while o < len(m):
        n, = struct.unpack_from("<I", m, o + 4)
        if m[o + 8:o + 12] in kinds:
            p, e = o + 24, o + n
            while p < e:
                sz, fl, form = struct.unpack_from("<III", m, p + 4)
                d = m[p + 24:p + 24 + sz]
                yield m[p:p + 4], form, fl, list(fields(zlib.decompress(d[4:]) if fl & 0x40000 else d))
                p += 24 + sz
        o += n


def fields(d):
    j = 0
    while j + 6 <= len(d):
        n, = struct.unpack_from("<H", d, j + 4)
        yield d[j:j + 4], d[j + 6:j + 6 + n]
        j += 6 + n


def effects(fs):
    out = []
    for k, v in fs:
        if k == b"EFID": out.append([struct.unpack("<I", v)[0], 0.0, 0, 0])
        elif k == b"EFIT": out[-1][1:3] = struct.unpack_from("<fII", v)[0], struct.unpack_from("<fII", v)[2]
        elif k == b"CTDA" and out: out[-1][3] += 1
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--exe", default="build/host/tests/world_sweep")
    ap.add_argument("--data", default=str(Path.home() / "OpenSK-Vita-data"))
    ap.add_argument("--esm", default=str(ESM))
    ap.add_argument("--save", default="")
    ap.add_argument("--out", default="")
    ap.add_argument("--only", default="")
    ap.add_argument("--kinds", default="AWBK", help="A what is taken in, W worn, B abilities, blessings and diseases, K perks that give an ability")
    ap.add_argument("--all", action="store_true", help="say what every thing did")
    a = ap.parse_args()
    out = Path(a.out or tempfile.mkdtemp(prefix="things_"))
    out.mkdir(parents=True, exist_ok=True)
    mgef, thing, ench, spel = {}, collections.OrderedDict(), {}, {}
    for t, form, fl, fs in records(a.esm, (b"MGEF", b"ALCH", b"INGR", b"ENCH", b"ARMO", b"SPEL", b"PERK")):
        if t == b"MGEF":
            d = dict(fs)[b"DATA"]
            flags, = struct.unpack_from("<I", d, 0)
            arch, av = struct.unpack_from("<Ii", d, 64)
            second, = struct.unpack_from("<i", d, 88)
            mgef[form] = dict(flags=flags, arch=arch, av=av, edid=dict(fs)[b"EDID"].split(b"\0")[0].decode(), av2=second, cond=b"CTDA" in dict(fs))
        if t == b"SPEL": spel[form] = effects(fs)
        if t == b"PERK":  # what gives an ability
            of, kind = [], -1
            for k, v in fs:
                if k == b"PRKE": kind = v[0]
                elif k == b"DATA" and kind == 1: of.append(struct.unpack("<I", v)[0])
            if of: thing[form] = ("K", of, dict(fs)[b"EDID"].split(b"\0")[0].decode())
        elif t == b"ENCH": ench[form] = effects(fs)
        elif t == b"SPEL" and b"FULL" in dict(fs) and struct.unpack_from("<I", dict(fs)[b"SPIT"], 8)[0] in (1, 4, 10): thing[form] = ("B", effects(fs), dict(fs)[b"EDID"].split(b"\0")[0].decode())
        elif t in (b"ALCH", b"INGR"): thing[form] = ("A", effects(fs)[:1 if t == b"INGR" else 99], dict(fs)[b"EDID"].split(b"\0")[0].decode())
        elif t == b"ARMO" and any(k == b"EITM" for k, _ in fs) and not fl & 4: thing[form] = ("W", struct.unpack("<I", dict(fs)[b"EITM"])[0], dict(fs)[b"EDID"].split(b"\0")[0].decode())
    for f, (k, e, ed) in thing.items():
        if k == "K": thing[f] = (k, [x for s in e for x in spel.get(s, [])], ed)
    seen = set()
    for f in list(thing): # one of each enchantment
        k, e, ed = thing[f]
        if k != "W": continue
        if e in seen or e not in ench: del thing[f]
        else: seen.add(e); thing[f] = (k, ench[e], ed)
    only = {int(x, 16) for x in a.only.split(",") if x}
    lst = out / "things.txt"
    lst.write_text("".join(f"{k} {f:08X}\n" for f, (k, _, _) in thing.items() if (f in only if only else k in a.kinds)))
    places = out / "places.txt"
    places.write_text("I 000133C6 -255 -380 8 0 RiverwoodSleepingGiantInn\n")
    cmd = [a.exe, "--data", a.data.rstrip("/") + "/", "--places", str(places)] + (["--save", a.save] if a.save else [])
    with open(out / "log.txt", "w") as log:
        subprocess.run(cmd, stdout=log, stderr=subprocess.STDOUT, env=dict(os.environ, OSK_SWEEP_THINGS=str(lst)))
    names = re.findall(r'"(\w+)"', re.search(r"osk_av_names\[OSK_AV_NAMED_COUNT\] = \{(.*?)\};", (ROOT / "shared/include/osk/actor_values.h").read_text(), re.S)[1])
    rows = [l.rstrip("\n").split("\t") for l in open(out / "log.txt", errors="replace") if l.startswith("THING")]
    ate = [x[5] for x in rows if x[1] == "A"]
    rest = {av: sorted(float((re.findall(av + r"([+-][\d.]+)", x) or [0])[0]) for x in ate)[len(ate) // 2] if ate else 0. for av in ("Health", "Magicka", "Stamina")}
    n = bad = 0
    for line in open(out / "log.txt", errors="replace"):
        if not line.startswith("THING"): continue
        _, k, form, name, r, change, listed, left = line.rstrip("\n").split("\t")
        n += 1
        bars = {"Health": 0., "Magicka": 0., "Stamina": 0.} if k == "A" else {} # (they grow back meanwhile)
        got = {m[0]: float(m[1]) for m in re.findall(r"(\w+?)([+-][\d.]+)", change)}
        want, say = collections.Counter(), []
        for e, mag, dur, c in thing[int(form, 16)][1]:
            g = mgef.get(e)
            if not g or c or (g["cond"] and not a.all): continue
            sign = -1 if g["flags"] & 4 else 1
            if g["arch"] in (0, 5, 31, 34) and g["av"] >= 0: want[names[g["av"]]] += sign * mag
            if a.all or g["arch"] not in (0, 5, 31, 34) and not (k in "BK" and g["arch"] == 1): say.append(f"{g['edid']} (archetype {g['arch']}, {mag:g}, {dur} s)")
        for av, mag in want.items():
            if av in bars: bars[av] = mag; continue
            if abs(mag) > .01 and abs(got.get(av, 0.) - mag) > .02 + .02 * abs(mag): say.append(f"{av} {mag:+g}, got {got.get(av, 0.):+g}")
        for av, mag in bars.items():
            if int(r) == 0 and abs(got.get(av, 0.) - rest.get(av, 0.) - mag) > .6 + .05 * abs(mag): say.append(f"{av} {mag:+g}, got {got.get(av, 0.) - rest.get(av, 0.):+g}")
        left = " ".join(x for x in left.split() if not x.startswith(("InventoryWeight", *bars)))
        if left: say.append(f"LEFT {left}")
        if int(r): say.append(f"refused ({r})")
        if not say and not a.all: continue
        bad += 1
        print(f"{form} {thing[int(form, 16)][2]} \"{name}\": {'; '.join(say)}   | {change} | {listed}")
    print(f"{bad} to look at of {n} (asked for {len(lst.read_text().splitlines())}); log in {out}")


if __name__ == "__main__":
    main()
