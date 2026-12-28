"""Reads the logs of both games and says what differs.

A log line of the probe is "OSK S time what" (a step, an answer), "OSK F time who key=value ..." (what one is like, written when it
changed) or "OSK E time who event" (its animation says so); of ours alone "OSK P time ref words" (engine/app/host/facts.h). For each
step and each actor the values seen are put together; two games differ where they do not end alike or one shows what the other
never does. Several runs of a game (NAME.original.2.log) count as one: what any of them did is what the game does."""
import collections
import fnmatch
import glob
import os
import re

from probe import EVENTS as ASKED

EVENTS = {e.lower() for e in ASKED}

LINE = re.compile(r"OSK ([SFEP]) (-?[\d.]+) (.*?)\s*$")
NUMBERS = {"hp": 15, "moved": 0, "height": 0}
SKIP = ("x", "y", "z", "ref")


def number(v):
    try:
        return float(v)
    except ValueError:
        return None


def read(path):
    """{(scene, step, who, key): (last value, all values)}"""
    out, scene, step, now, began = {}, "", "", {}, {}
    steps = []
    lines = []
    last, who_is = 0.0, {}
    for raw in open(path, errors="replace"):
        m = LINE.search(raw)
        if not m:
            continue
        if m[1] == "P":  # by the simulator's clock and with its number: where it stands in the log says when
            ref, words = m[3].split(" ", 1)
            lines.append((last, "P", (str(int(ref, 16)), words)))
            continue
        last = float(m[2])
        lines.append((last, m[1], m[3]))
        if m[1] == "F":
            r = re.search(r" ref=(-?\d+)", m[3])
            if r:
                who_is[str(int(r[1]) & 0xFFFFFFFF)] = m[3].split(" ", 1)[0].lower()
    # threads write a little out of order: a step begins at its time
    order = {"S": 0, "F": 1, "E": 1, "P": 1}
    lines.sort(key=lambda x: (x[0], order[x[1]]))

    def put(who, key, v):
        k = (scene, step, who, key)
        if k in out:
            out[k][1].append(v)
            out[k][0] = v
        else:
            out[k] = [v, [v]]

    for t, kind, text in lines:
        if kind == "S":
            w = text.split(" ", 1)
            if w[0] == "scene":
                scene, step, now, began = w[1], "", {}, {}
            elif w[0] == "step":
                step = w[1]
                steps.append((scene, step))
                began = {who: dict(f) for who, f in now.items()}
                for who, f in now.items():
                    for k, v in f.items():
                        if k not in SKIP:
                            put(who, k, v)
                    put(who, "moved", 0)
            elif w[0] == "ask":
                who, _, rest = w[1].partition(".")
                key, _, v = rest.partition("=")
                put(who.lower(), "ask " + key, v.strip().lower())
        elif kind == "E":
            who, ev = text.split(" ", 1)
            if ev.lower() not in EVENTS:
                continue
            put(who.lower(), "event " + ev.lower(), "yes")
        elif kind == "F":
            who, *facts = text.split()
            who = who.lower()
            f = {k.lower(): v.lower() for k, _, v in (x.partition("=") for x in facts)}
            for k, v in f.items():
                if k not in SKIP and now.get(who, {}).get(k) != v or k not in SKIP and (scene, step, who, k) not in out:
                    put(who, k, v)
            now[who] = f
            b = began.setdefault(who, f)
            try:
                put(who, "moved", max(abs(float(f["x"]) - float(b["x"])), abs(float(f["y"]) - float(b["y"]))))
            except (KeyError, ValueError):
                pass
        elif kind == "P":
            if text[0] in who_is:  # (the others are not of the scene)
                put(who_is[text[0]], "fault: " + text[1], "yes")
    return out, steps


def runs(out, scene, game):
    return [read(p) for p in sorted(glob.glob(f"{out}/{scene}.{game}*.log")) if re.search(rf"\.{game}(\.\d+)?\.log$", p)]


def moved(v):
    v = max(number(x) or 0 for x in v)
    return "stays" if v < 40 else "a little" if v < 160 else "goes"


def same(key, a, b):
    """a, b: (last, all) of one run each"""
    if key == "moved":
        return moved(a[1]) == moved(b[1]) or "a little" in (moved(a[1]), moved(b[1]))
    x, y = number(a[0]), number(b[0])
    if x is not None and y is not None:
        if key == "hp":  # (below 0: a blow that was more than enough)
            return abs(max(x, 0) - max(y, 0)) <= 15
        if key.startswith("ask"):
            return abs(x - y) <= max(0.02 * max(abs(x), abs(y)), 0.51 if abs(x) > 20 else 0.011)
    return a[0] == b[0]


def show(key, v):
    if key == "moved":
        return moved(v[1])
    s = [x for i, x in enumerate(v[1]) if i == 0 or x != v[1][i - 1]]
    return " ".join(map(str, s[:6])) + (" ..." if len(s) > 6 else "")


def shown(v):
    """the values of a step without the one it came with, if it did not keep that: a change just before or just after the step's
    beginning is the same change"""
    s = [x for i, x in enumerate(v) if i == 0 or x != v[i - 1]]
    return s[1:] or s


def differences(out, run):
    a, b = runs(out, run, "original"), runs(out, run, "ours")
    if not a or not b:
        return None
    rows = []
    keys = collections.OrderedDict()
    for facts, _ in a + b:
        for k in facts:
            keys[k] = 1
    unlike = {}  # who is dead in one game only: (scene, who) -> the step it began; nothing they do after that can be compared
    for k in keys:
        if k[3] == "dead":
            ends = [{f[k][0] for f, _ in g if k in f} for g in (a, b)]
            if ends[0] and ends[1] and ends[0].isdisjoint(ends[1]):
                unlike.setdefault((k[0], k[2]), []).append(k[1])
    for k in keys:
        x, y = [f[k] for f, _ in a if k in f], [f[k] for f, _ in b if k in f]
        name = k[3]
        apart = unlike.get((k[0], k[2]), [])
        if k[1] in apart and not (name == "dead" and k[1] == apart[0]) and not name.startswith("fault"):
            continue
        if name.startswith("fault"):
            rows.append((k, "no", "yes"))
        elif name.startswith("event"):
            if bool(x) != bool(y) and max(len(x), len(y)) >= max(len(a) if x else len(b), 1):
                rows.append((k, "yes" if x else "no", "yes" if y else "no"))
        elif (not x or not y) and not name.startswith("ask"):
            continue  # (a step too short for a look at them, or somebody only one of the runs had time to see)
        elif not x or not y:
            rows.append((k, show(name, x[0]) if x else "(nothing)", show(name, y[0]) if y else "(nothing)"))
        elif not any(same(name, p, q) for p in x for q in y):
            rows.append((k, show(name, x[0]), show(name, y[0])))
        elif not number(x[0][0]) and name not in ("moved",) and not name.startswith("ask"):
            seen, ours = {v for p in x for v in shown(p[1])}, {v for p in y for v in shown(p[1])}
            if seen.isdisjoint(ours) or (len(seen) > 1) != (len(ours) > 1) and seen != ours and number(next(iter(seen))) is None:
                rows.append((k, show(name, x[0]), show(name, y[0])))
    return rows


def known_ones(path):
    lines = (line.split("#")[0].strip().lower() for line in open(path)) if os.path.isfile(path) else ()
    return [x for x in lines if x]


def unknown(out, names, known_file):
    """{scene run: the differences that are not known}"""
    known = known_ones(known_file)
    found = {}
    for run in names:
        for (scene, step, who, key), _, _ in differences(out, run) or ():
            name = f"{scene}/{step}/{who}/{key}".lower()
            if not any(fnmatch.fnmatchcase(name, p) for p in known):
                found.setdefault(run, set()).add(name)
    return found


def report(out, names, known_file, everything, before=None):
    """before: what `unknown` gave for another run of ours; what was not there then is chance"""
    known = known_ones(known_file)
    new = chance = 0
    text = []
    for run in names:
        rows = differences(out, run)
        if rows is None:
            text.append(f"{run}: no logs of both games")
            new += 1
            continue
        last = None
        for (scene, step, who, key), x, y in rows:
            name = f"{scene}/{step}/{who}/{key}".lower()
            is_known = any(fnmatch.fnmatchcase(name, p) for p in known)
            if not is_known and before is not None and name not in before.get(run, ()):
                chance += 1
                continue
            if is_known and not everything:
                continue
            new += not is_known
            if (scene, step) != last:
                text.append(f"\n{scene}, {step}")
                last = (scene, step)
            text.append(f"  {who:12s} {key:34s} original: {x:24s} ours: {y}{'   (known)' if is_known else ''}")
    text.append(f"\n{new} differences that are not known" + (f" ({chance} more in one of two runs only)" if chance else ""))
    open(out + "/differences.txt", "w").write("\n".join(text) + "\n")
    print("\n".join(text))
    return 1 if new else 0
