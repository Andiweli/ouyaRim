#!/usr/bin/env python3
"""The same line-up before the camera of the original game and of the real Vita, in pairs (docs/audit/SIDE_BY_SIDE.md).

  scripts/line_up.py vita [PART..]        writes build/line_up/PART.txt, a script for the Vita (at most 3 minutes each) ..
  scripts/line_up.py original [PART..]    plays it in the original on this computer (no window, no sound): build/line_up/PART/
  scripts/line_up.py sheet PART RUN       .. and puts both on one sheet, build/line_up/PART.png. RUN: the run's folder in
                                          bench/hardware (its pictures are in ~/OpenSK-Vita-shots/RUN), or a folder of pictures
  scripts/line_up.py list                 the parts and who is in them

The pictures show the game's own work: they stay on this computer."""
import glob
import os
import pickle
import re
import struct
import subprocess
import sys
import time
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import side_by_side as sbs  # noqa: E402

OUT = os.path.join(ROOT, "build", "line_up")
SHOTS = os.path.expanduser("~/OpenSK-Vita-shots")
SPOT = -13700  # open tundra west of Whiterun. Everybody comes 500 units further east than the one before, so that nobody lies in
ROW = [-8000 + 500 * i for i in range(12)]  # the picture of the next; the camera is south of them and looks north
CLEAR, HOUR = "81a", 13  # SkyrimClear


def heights(kept):
    """the land of the cells -2,-4 and -1,-4 of Tamriel: {cell x: 33 rows of 33 heights}, 128 units apart (kept, made once)"""
    if os.path.isfile(kept):
        return pickle.load(open(kept, "rb"))
    d = open(sbs.GAME + "/Skyrim.esm", "rb").read()
    out, cell, todo = {}, None, [(24 + struct.unpack_from("<I", d, 4)[0], len(d))]
    while todo:
        at, end = todo.pop()
        while at < end:
            tag, size, flags = d[at:at + 4], *struct.unpack_from("<II", d, at + 4)
            if tag == b"GRUP":
                label, kind = d[at + 8:at + 12], struct.unpack_from("<I", d, at + 12)[0]
                if (kind == 0 and label == b"WRLD") or (kind == 1 and label == b"\x3c\0\0\0") or kind in (4, 5) or (kind in (6, 9) and cell):
                    todo += [(at + size, end), (at + 24, at + size)]
                    break
                at += size
                continue
            b = d[at + 24:at + 24 + size]
            if tag in (b"CELL", b"LAND") and flags & 0x40000:
                b = zlib.decompress(b[4:])
            if tag == b"CELL":
                i = b.find(b"XCLC")
                x, y = struct.unpack_from("<ii", b, i + 6) if i >= 0 else (0, 0)
                cell = (x,) if y == -4 and x in (-2, -1) else None
            elif tag == b"LAND" and cell:
                i = b.index(b"VHGT") + 6
                row, rows = struct.unpack_from("<f", b, i)[0], []
                for r in range(33):
                    g = struct.unpack_from("<33b", b, i + 4 + 33 * r)
                    row += g[0]
                    rows.append([8 * (row + sum(g[1:c + 1])) for c in range(33)])
                out[cell[0]] = rows
            at += 24 + size
    pickle.dump(out, open(kept, "wb"))
    return out


def ground(land, x, y):
    """the highest of the four corners around: one falls the rest"""
    cx = x // 4096
    c, r = (x - cx * 4096) // 128, (y + 4 * 4096) // 128
    return max(land[cx][r + j][c + i] for i in (0, 1) for j in (0, 1))


class Scene:
    """one list of steps, written down for either game"""

    def __init__(self, forms, land):
        self.land, self.start = land, ground(land, ROW[0], SPOT - 250) + 20
        self.f, self.steps, self.names, self.secs, self.turn = forms, [], [], 0.0, -1

    def form(self, name):
        return "%x" % self.f[name.lower()]

    def add(self, *step):
        self.steps.append(step)

    def con(self, *lines):
        self.add("con", list(lines))

    def wait(self, s):
        self.secs += s
        self.add("wait", s)

    def shot(self, name):
        self.secs += 0.3
        self.names.append(name)
        self.add("shot", name)

    def stand(self, back, pitch=4, yaw=0):
        """so far south of the spot, facing it"""
        x, y = ROW[self.turn % len(ROW)], SPOT - back
        self.add("stand", x, y, ground(self.land, x, y) + 20, yaw, pitch)

    def next(self, back=250, pitch=4, yaw=0):
        self.turn += 1
        self.stand(back, pitch, yaw), self.wait(0.7)

    def place(self, form, back, pitch=4):
        """one of these on the next spot. The original puts it up to 200 units beside the one it is made at, wherever that one
        looks and whatever distance is asked for: so it is made on the spot itself and looked at from far enough"""
        self.next(0), self.add("place", form), self.stand(back, pitch)

    def bring(self, ref, back, pitch=4):
        """somebody of the game's own to the spot, facing the camera"""
        self.next(0, yaw=180), self.add("bring", "%x" % self.f[ref], *self.steps[-2][1:4]), self.stand(back, pitch), self.wait(1.5)

    def held(self, on):
        self.add("held", on)


def creature(label, base, far=400):
    """stands, attacks (or runs), lies dead. Nobody moves until it is told to."""
    def f(s):
        s.con("tai"), s.place(s.form(base), far, 4 if far < 600 else 0), s.wait(2.5), s.shot(label)
        s.con("tai", "tcai"), s.wait(1.6), s.shot(label + " 1"), s.wait(1.0), s.shot(label + " 2"), s.wait(1.4), s.shot(label + " 3")
        s.con("tcai", "killall"), s.wait(2.2), s.shot(label + " dead")
    f.label = label
    return f


def summon(label, spell):
    """comes, stands there, goes"""
    def f(s):
        s.next(300, 8), s.add("spell", s.form(spell)), s.wait(1.2), s.held(True), s.wait(1.6), s.held(False), s.wait(0.8), s.shot(label + " comes")
        s.wait(3.5), s.shot(label), s.con("killall"), s.wait(0.7), s.shot(label + " goes"), s.wait(3)
    f.label = label
    return f


def spell(label, form, stream=False, pitch=10, at=None):
    """in the hand, on its way, where it strikes"""
    def f(s):
        s.bring(at, 350) if at else s.next(250, pitch)
        s.add("spell", s.form(form)), s.wait(1.2)
        s.held(True), s.wait(1.4), s.shot(label + (" stream" if stream else " hand"))
        if stream:
            s.wait(1), s.shot(label + " stream 2")
        s.held(False)
        for i, t in enumerate((0.25, 0.4, 0.8, 1.5)):
            s.wait(t), s.shot(f"{label} {i + 1}")
        if at:
            s.con("killall")
    f.label = label
    return f


def raised(s):
    """a dead one gets up, and is ashes when it dies again"""
    s.bring("heimskrref", 220, 16), s.con("prid %x" % s.f["heimskrref"], "kill"), s.wait(3), s.shot("body")
    s.add("spell", s.form("RaiseZombie")), s.wait(1.2), s.held(True), s.wait(1.6), s.held(False), s.wait(1), s.shot("raised 1"), s.wait(6), s.shot("raised 2")
    s.con("killall"), s.wait(1.2), s.shot("ashes 1"), s.wait(3), s.shot("ashes 2")


raised.label = "raised"


def dressed(s):
    """a follower as she comes, in what she is given, and in her own again; a rich man robbed when dead"""
    s.turn += 1  # (a steep rock)
    s.bring("housecarlwhiterunref", 170), s.wait(1.5), s.shot("lydia")
    lydia, nazeem = ("prid %x" % s.f[x] for x in ("housecarlwhiterunref", "nazeemref"))
    gear = [s.form(x) for x in ("ArmorDaedricCuirass", "ArmorDaedricHelmet", "ArmorDaedricBoots", "ArmorDaedricGauntlets", "DaedricGreatsword")]
    s.con(lydia, "setplayerteammate 1", *["additem %s 1" % g for g in gear]), s.wait(3), s.shot("lydia given")
    s.con(lydia, *["removeitem %s 1" % g for g in gear]), s.wait(3), s.shot("lydia own")
    s.bring("nazeemref", 170, 14), s.wait(1.5), s.shot("nazeem")
    s.con(nazeem, "kill"), s.wait(4), s.shot("nazeem dead"), s.con(nazeem, "removeallitems"), s.wait(2), s.shot("nazeem robbed")


dressed.label = "dressed"

def thing(label, base, far=200):
    """lies there"""
    def f(s):
        s.place(s.form(base), far, 14), s.wait(1), s.shot(label), s.wait(4), s.shot(label + " later")
    f.label = label
    return f


PARTS = {
    "animals": [creature("chicken", "EncChicken", 220), creature("cow", "EncCow"), creature("deer", "EncDeer"), creature("elk", "EncElk"), creature("fox", "EncFox", 250),
                creature("goat", "EncGoatWild"), creature("hare", "EncHare", 220), creature("horse", "EncHorseBrown"), creature("dog", "EncDog", 300), creature("mammoth", "EncMammothWild", 750),
                creature("horker", "EncHorker"), creature("mudcrab", "EncMudcrabMedium", 250)],
    "beasts": [creature("wolf", "EncWolf", 320), creature("bear", "EncBear"), creature("sabrecat", "EncSabreCat"), creature("skeever", "EncSkeever", 250), creature("spider", "EncFrostbiteSpider"),
               creature("troll", "EncTroll"), creature("giant", "EncGiant01", 700), creature("draugr", "EncDraugr01Melee1HHeadM00"), creature("skeleton", "EncSkeleton01Melee1H"),
               creature("falmer", "EncFalmer01MeleeA"), creature("chaurus", "EncChaurus"), creature("icewraith", "EncIceWraith")],
    "fighters": [creature("bandit", "EncBandit01Melee1HTankNordM"), creature("bandit2h", "EncBandit01Melee2HBerserkNordM"), creature("dremora", "EncDremoraMelee01"), creature("werewolf", "EncWerewolf06"),
                 creature("dwarvenspider", "EncDwarvenSpider02"), creature("sphere", "EncDwarvenSphere02"), creature("centurion", "EncDwarvenCenturion01", 550), creature("frostatronach", "EncAtronachFrost"),
                 creature("dragon", "EncDragon01Fire", 1000)],
    "casters": [creature("flameatronach", "EncAtronachFlame"), creature("stormatronach", "EncAtronachStorm"), creature("spriggan", "EncSpriggan"), creature("hagraven", "EncHagraven"),
                creature("wispmother", "EncWispMother"), creature("dragonpriest", "EncDragonPriest"), creature("vampire", "EncVampire00NordF"), creature("warlock", "EncWarlock01TemplateFire"),
                creature("shaman", "EncFalmer01Shaman"), creature("dremoramage", "EncDremoraWarlock01"), creature("archer", "EncDremoraMissile01")],
    "summons": [summon("familiar", "ConjureFamiliar"), summon("flame", "ConjureFlameAtronach"), summon("frost", "ConjureFrostAtronach"), summon("storm", "ConjureStormAtronach"),
                dressed, raised, summon("dremora", "ConjureDremoraLord")],
    "things": [thing("ashes", "DefaultAshPile1"), thing("ghostashes", "DefaultAshPileGhost"), thing("darkashes", "DefaultAshPileDarkGhost"), thing("blackashes", "DefaultAshPileGhostBlack")],
    "ghosts": [creature("ghost", "encGhost01Magic", 250), creature("sovngarde", "DunYsgramorsTomb_LvlGhostMelee2HMale", 250), creature("stag", "DA05QuestingBeastGhost", 300),
               creature("kilkreath", "dunKilkreathGhostMelee", 250)],
    "spells": [spell("firebolt", "Firebolt"), spell("fireball", "Fireball"), spell("icespike", "IceSpike"), spell("icestorm", "IceStorm", pitch=2), spell("lightning", "LightningBolt"),
               spell("chain", "ChainLightning", at="elrindirref"), spell("paralyze", "Paralyze", at="anoriathref"),
               spell("soultrap", "SoulTrap", at="belethorref"), spell("fury", "Fury", at="arcadiaref"),
               spell("firerune", "FireRune", pitch=20)],
    "streams": [spell("flames", "Flames", True), spell("frostbite", "Frostbite", True), spell("sparks", "Sparks", True), spell("ward", "WardLesser", True, 0), spell("healing", "Healing", True, 0),
                spell("oakflesh", "Oakflesh", pitch=20), spell("candlelight", "Candlelight", pitch=0), spell("magelight", "Magelight")],
}


def build(part, forms, land):
    s = Scene(forms, land)
    for f in PARTS[part]:
        f(s)
    return s


def for_vita(s):
    o = ["limit 20", f"go 3c {ROW[0]} {SPOT - 250} {s.start} 0", "console tgm", f"console set gamehour to {HOUR}", f"console fw {CLEAR}", "console set timescale to 0", "console player.setav magicka 9000",
         "console killall", "console tcai", "view 1", "wait 3"]
    for st in s.steps:
        k = st[0]
        if k == "con":
            o += ["console " + c for c in st[1]]
        elif k == "place":
            o.append(f"console player.placeatme {st[1]} 1 1")  # (ours keeps to the distance: 200 without one)
        elif k == "bring":
            o += [f"console prid {st[1]}", "console enable", "console moveto player"]
        elif k == "wait":
            o.append(f"wait {st[1]:g}")
        elif k == "shot":
            o.append("shot " + st[1])
        elif k == "stand":
            o += ["tp %d %d %d %d" % st[1:5], "look %d %d" % (st[4], -st[5])]
        elif k == "spell":
            o += ["console player.addspell " + st[1], "spell 1 " + st[1], "press r"]
        elif k == "held":
            o.append("hold r" if st[1] else "hold 0")
    return "\n".join(o + ["quit"]) + "\n"


# the console typed faster than the tools do it, and only what changes: a part takes half as long. It runs at about 50 frames a second
QUICK = """
SEC = 50
def typ(s):
    global t
    for c in s: out.append('%d tap %d' % (t, DIK[c])); t += 3
def cons(cmds):
    global t
    typ('`'); t += 20
    for c in cmds: typ(c.lower() + '\\n'); t += 6
    typ('`'); t += 12
at = {}
def stand(x, y, z, yaw, pitch):
    new = {'setpos x': '%d' % x, 'setpos y': '%d' % y, 'setangle z': '%g' % yaw, 'setangle x': '%g' % pitch}
    say = ['player.%s %s' % k for k in new.items() if at.get(k[0]) != k[1]]; at.update(new)
    cons(say + ['player.setpos z %d' % z])
"""


def for_original(s):
    o = [QUICK, "start('riverwood')", f"cons(['tgm','fw {CLEAR}','set gamehour to {HOUR}','cow tamriel -2 -4']); wait(12)",
         f"stand({ROW[0]},{SPOT - 250},{s.start},0,4); wait(1)", f"cons(['fw {CLEAR}','set gamehour to {HOUR}','set timescale to 0','player.setav magicka 9000','killall','tcai']); wait(2)", "drawn = False"]
    for st in s.steps:
        k = st[0]
        if k == "con":
            o.append(f"cons({st[1]!r})")
        elif k == "place":
            o.append(f"cons(['player.placeatme {st[1]} 1'])")
        elif k == "bring":  # (its moveto puts them beside the player)
            o += [f"cons(['prid {st[1]}','enable','moveto player']); wait(1)", "cons(['setpos x %d','setpos y %d','setpos z %d','setangle z 180'])" % st[2:]]
        elif k == "wait":
            o.append(f"wait({st[1]:g})")
        elif k == "shot":
            o.append(f"dump({st[1].replace(' ', '_')!r})")
        elif k == "stand":
            o.append("stand(%d,%d,%d,%d,%d)" % st[1:])
        elif k == "spell":
            o += [f"cons(['player.addspell {st[1]}','player.equipspell {st[1]} right'])", "if not drawn: tap('r'); wait(1); drawn = True", "wait(1.5)"]  # (the hands come up first)
        elif k == "held":
            o.append(f"button(0,{st[1]})")
    return "\n".join(o) + "\n"


def ours_pictures(run):
    """{name: file} of a run on the Vita"""
    d = run if os.path.isdir(run) else os.path.join(ROOT, "bench", "hardware", run)
    log = os.path.join(d, "log.txt")
    if os.path.isfile(log):
        named = re.findall(r"script: picture (\d+) = (.*)", open(log, errors="replace").read())
        shots = os.path.join(SHOTS, os.path.basename(os.path.normpath(d)))
        return {n.strip(): f"{shots}/shot_{i}.bmp" for i, n in named}
    return {os.path.splitext(os.path.basename(p))[0].replace("_", " "): p for p in glob.glob(d + "/*.png") + glob.glob(d + "/*.bmp")}


def sheet(part, run, names):
    from PIL import Image, ImageDraw
    theirs = {os.path.splitext(os.path.basename(p))[0].replace("_", " "): p for p in glob.glob(f"{OUT}/{part}/*.png")}
    ours = ours_pictures(run) if run else {}
    w, h, pairs = 480, 272, 2
    rows = (len(names) + pairs - 1) // pairs
    m = Image.new("RGB", (w * 2 * pairs + 8 * (pairs - 1), rows * h), "white")
    d = ImageDraw.Draw(m)
    for i, n in enumerate(names):
        for side, (what, p) in enumerate((("original", theirs.get(n)), ("ours", ours.get(n)))):
            x, y = (i % pairs) * (2 * w + 8) + side * w, i // pairs * h
            if p and os.path.isfile(p):
                m.paste(Image.open(p).convert("RGB").resize((w, h)), (x, y))
            else:
                d.rectangle((x, y, x + w - 1, y + h - 1), fill="gray")
            t = f"{n}: {what}" + ("" if p and os.path.isfile(p) else ", no picture")
            d.rectangle((x, y, x + 8 + 7 * len(t), y + 14), fill="black"), d.text((x + 4, y + 2), t, fill="yellow")
    m.save(f"{OUT}/{part}.png")
    print(f"{OUT}/{part}.png", f"{len(names)} pairs; original {len(set(names) & set(theirs))}, ours {len(set(names) & set(ours))}")


def main():
    if len(sys.argv) < 2 or sys.argv[1] not in ("vita", "original", "sheet", "list"):
        sys.exit(__doc__)
    what, rest = sys.argv[1], sys.argv[2:]
    parts = [p for p in (rest[:1] if what == "sheet" else rest) or PARTS]
    for p in parts:
        if p not in PARTS:
            sys.exit(f"no part {p}: {', '.join(PARTS)}")
    os.makedirs(OUT, exist_ok=True)
    os.makedirs(sbs.OUT, exist_ok=True)
    forms = sbs.editor_ids(sbs.OUT)
    land = heights(OUT + "/land.pickle")
    for p in parts:
        s = build(p, forms, land)
        if what == "list":
            print(f"{p:9s} {s.secs:4.0f} s, {len(s.names):2d} pictures: {', '.join(f.label for f in PARTS[p])}")
        elif what == "vita":
            open(f"{OUT}/{p}.txt", "w").write(for_vita(s))
            print(f"{OUT}/{p}.txt", f"about {s.secs + 25:.0f} s, {len(s.names)} pictures")
        elif what == "sheet":
            sheet(p, rest[1] if len(rest) > 1 else None, s.names)
        else:
            while sbs.original_runs():  # one at a time
                time.sleep(2)
            scene = f"{OUT}/{p}.original.py"
            open(scene, "w").write(for_original(s))
            for _ in range(4):  # (it can crash while it starts)
                subprocess.run([sbs.TOOLS + "/run.sh", "line_up_" + p, scene], check=True)
                if any(os.path.isfile(f"{sbs.TOOLS}/out/line_up_{p}/{n.replace(' ', '_')}.png") for n in s.names):
                    break
            os.makedirs(f"{OUT}/{p}", exist_ok=True)
            for q in glob.glob(f"{OUT}/{p}/*.png"):
                os.remove(q)
            for n in s.names:
                q = f"{sbs.TOOLS}/out/line_up_{p}/{n.replace(' ', '_')}.png"
                if os.path.isfile(q):
                    subprocess.run(["sips", "-Z", "960", q, "--out", f"{OUT}/{p}/{n.replace(' ', '_')}.png"], capture_output=True, check=True)
                    os.remove(q)
            sheet(p, None, s.names)


if __name__ == "__main__":
    main()
