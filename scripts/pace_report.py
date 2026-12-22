#!/usr/bin/env python3
"""Who runs back and forth, whose goal jumps back and forth, whose bound hands come free: from osk-sim's pace log.

  OSK_PACE=pace.tsv OSK_BOT=mq osk-sim --new-game ...   (engine/app/host/pace.h)
  scripts/pace_report.py pace.tsv [--ref 0002BF9F] [--json]

A turn-back: moving, and within 4 s moving the other way (more than 120 degrees), 60 units or more each way. A goal flip: the goal
goes from A to B (100 units or more) and back to A within 10 s. Two or more of either within 20 s is pacing. In a fight,
dead, riding or on a set piece's clip does not count."""
import argparse, collections, json, math, sys


def rows(path):
    f = open(path)
    names = f.readline().rstrip("\n").split("\t")
    text = {"ref", "qpkg", "spkg", "clip", "looks"}
    who = collections.defaultdict(list)
    for l in f:
        v = l.rstrip("\n").split("\t")
        if len(v) != len(names):
            continue
        r = {n: (x if n in text else float(x)) for n, x in zip(names, v)}
        who[r["ref"]].append(r)
    return who


def d2(a, b, k=("x", "y")):
    return math.hypot(a[k[0]] - b[k[0]], a[k[1]] - b[k[1]])


def counts(r):
    return not (r["combat"] or r["dead"] or r["rag"] or r["dir"] in (2, 3))


def turn_backs(rs):
    """[(t, x, y)] by legs: a leg ends when he has come 60 units back from its farthest point"""
    out, start, far = [], None, None
    for i, r in enumerate(rs):
        if not counts(r) or (i and (r["t"] - rs[i - 1]["t"] > 0.5 or d2(r, rs[i - 1]) > 150)):
            start = far = None
            continue
        if start is None:
            start = far = r
            continue
        if d2(r, start) > d2(far, start):
            far = r
        elif d2(far, start) >= 60 and d2(r, far) >= 60:
            ax, ay, bx, by = far["x"] - start["x"], far["y"] - start["y"], r["x"] - far["x"], r["y"] - far["y"]
            if (ax * bx + ay * by) / (math.hypot(ax, ay) * math.hypot(bx, by)) < -0.5 and r["t"] - far["t"] < 4:
                out.append((far["t"], far))
            start, far = far, r
        elif r["t"] - far["t"] > 4:
            start = far = r
    return out


def goal_flips(rs):
    out, hist = [], []  # hist: [(t, row)] of the goals in turn
    for r in rs:
        if not counts(r) or not r["dir"]:
            hist = []
            continue
        if not hist or d2(r, hist[-1][1], ("gx", "gy")) >= 100:
            if len(hist) >= 2 and d2(r, hist[-2][1], ("gx", "gy")) < 60 and r["t"] - hist[-1][0] < 10:
                out.append((r["t"], r))
            hist.append((r["t"], r))
        hist = hist[-4:]
    return out


def bursts(ev, gap=20.0, least=2):
    b, out = [], []
    for e in ev:
        if b and e[0] - b[-1][0] > gap:
            out.append(b); b = []
        b.append(e)
    out.append(b)
    return [x for x in out if len(x) >= least]


def hands(rs, bound=22.0, free=40.0):
    """[(t, on)] changes between hands together and apart while he is a prisoner (tied, or on a cart)"""
    out, on = [], None
    for r in rs:
        if r["dead"] or r["rag"] or r["hands"] < 0 or r["stage"] >= 145:
            continue
        now = True if r["hands"] < bound else False if r["hands"] > free else on
        if now is not None and now != on:
            out.append((r["t"], r))
            on = now
    return out


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("log"); a.add_argument("--ref", default=""); a.add_argument("--hands", default="", help="refs of prisoners, comma separated")
    a.add_argument("--json", action="store_true")
    o = a.parse_args()
    who, res = rows(o.log), {"turns": [], "flips": [], "hands": []}
    for ref, rs in who.items():
        if o.ref and ref.lower() != o.ref.lower():
            continue
        for key, ev in (("turns", turn_backs(rs)), ("flips", goal_flips(rs))):
            for b in bursts(ev):
                r = b[0][1]
                pk = collections.Counter((x[1]["qpkg"], int(x[1]["proc"]), x[1]["spkg"], int(x[1]["scene"])) for x in b)
                res[key].append(dict(ref=ref, n=len(b), t0=b[0][0], t1=b[-1][0], stage=int(r["stage"]), at=[r["x"], r["y"]], goal=[r["gx"], r["gy"]], by=[list(k) + [n] for k, n in pk.most_common(3)]))
        if ref in o.hands.lower().split(","):
            for t, r in hands(rs):
                res["hands"].append(dict(ref=ref, t=t, stage=int(r["stage"]), hands=r["hands"], tied=int(r["tied"]), dir=int(r["dir"]), clip=r["clip"], mode=int(r["mode"]), pkg=r["qpkg"]))
    if o.json:
        json.dump(res, sys.stdout, indent=1); return
    for key, title in (("turns", "turn back and forth"), ("flips", "goals back and forth")):
        L = sorted(res[key], key=lambda x: -x["n"])
        print(f"== {title}: {len(L)} bursts, {sum(x['n'] for x in L)} in all, {len({x['ref'] for x in L})} people of {len(who)}")
        for x in L[:40]:
            print(f"  {x['ref']} x{x['n']:<3} {x['t0']:7.1f}-{x['t1']:7.1f} s stage {x['stage']:<4} at ({x['at'][0]:.0f} {x['at'][1]:.0f}) goal ({x['goal'][0]:.0f} {x['goal'][1]:.0f})  " +
                  "; ".join(f"quest {b[0]} proc {b[1]} sched {b[2]} scene {b[3]} x{b[4]}" for b in x["by"]))
    for x in sorted(res["hands"], key=lambda x: (x["ref"], x["t"])):
        print(f"  hands {x['ref']} {x['t']:7.1f} s stage {x['stage']:<4} {x['hands']:5.1f} apart, tied {x['tied']} dir {x['dir']} clip {x['clip']} mode {x['mode']} pkg {x['pkg']}")


if __name__ == "__main__":
    main()
