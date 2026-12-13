#!/usr/bin/env python3
"""Lines up two event traces and shows where they drift apart.

  trace_diff.py A B [--anchor TEXT] [--kinds stage,scene,phase,...] [--match REGEX] [--tol SECONDS] [--all]

A and B are either engine logs (the `TRACE <simtime> <kind> <text>` lines the engine writes, on by default) or plain
timeline files with one event per line, `<seconds> <kind> <text>` (`#` starts a comment). A timeline file is how a
reference run is written down by hand from a capture of the original game, e.g.

    # REF, seconds of video
    487.0 ui race menu closed
    626.0 stage MQ101 100
    641.0 present 000d07b4.imagespacemodifier.apply

Events are keyed by kind and text, with numbers that change from run to run (durations, positions, clip lengths)
blanked out. The n-th time a key shows up in A is paired with the n-th in B. Times are taken relative to the first
event matching --anchor on each side (default: the start of each trace), so the table reads "seconds after the
anchor". The report lists paired events in A's order with their delta (B - A), flags those whose delta changed by more
than --tol from the previous pair (where the drift starts), then what only one side has.

Typical use, two engine runs of the opening:
    trace_diff.py old.log new.log --anchor "race menu closed" --kinds stage,scene,phase,present,ui
"""
import argparse
import re
import sys
from collections import defaultdict

TRACE = re.compile(r"\bTRACE\s+(-?\d+(?:\.\d+)?)\s+(\S+)\s?(.*)$")
PLAIN = re.compile(r"^\s*(-?\d+(?:\.\d+)?)\s+(\S+)\s?(.*)$")
# numbers that are measurements, not identities: decimals ("4.50s", "1.00"), and "(206 ms)" style suffixes
NOISE = [
    (re.compile(r"\(\d+ ms\)"), "(ms)"),
    (re.compile(r"-?\d+\.\d+s?\b"), "#"),
    (re.compile(r"\bx\d+\b"), "x#"),
]


def norm(kind, text):
    t = text.strip()
    for rx, rep in NOISE:
        t = rx.sub(rep, t)
    return f"{kind} {t}".strip()


def load(path, kinds, match):
    out = []
    with open(path, errors="replace") as f:
        for line in f:
            if line.lstrip().startswith("#"):
                continue
            m = TRACE.search(line) or (None if "TRACE" in line else PLAIN.match(line))
            if not m:
                continue
            t, kind, text = float(m.group(1)), m.group(2), m.group(3)
            if kinds and kind not in kinds:
                continue
            key = norm(kind, text)
            if match and not match.search(key):
                continue
            out.append((t, key, f"{kind} {text}".strip()))
    return out


def anchored(events, anchor):
    if not events:
        return events, 0.0
    t0 = events[0][0]
    if anchor:
        hit = [e for e in events if anchor.lower() in e[2].lower()]
        if not hit:
            sys.exit(f"anchor {anchor!r} not found")
        t0 = hit[0][0]
    return [(t - t0, k, raw) for t, k, raw in events], t0


def keep(anch, kinds, match):
    events, t0 = anch
    return [e for e in events if (not kinds or e[1].split(" ", 1)[0] in kinds) and (not match or match.search(e[1]))], t0


def pair(a, b):
    seen_b = defaultdict(list)
    for i, (_, k, _) in enumerate(b):
        seen_b[k].append(i)
    used = defaultdict(int)
    pairs, only_a, taken = [], [], set()
    for ea in a:
        k = ea[1]
        n = used[k]
        used[k] += 1
        if n < len(seen_b[k]):
            j = seen_b[k][n]
            taken.add(j)
            pairs.append((ea, b[j]))
        else:
            only_a.append(ea)
    only_b = [e for j, e in enumerate(b) if j not in taken]
    return pairs, only_a, only_b


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("a")
    ap.add_argument("b")
    ap.add_argument("--anchor", help="text of the event both sides are timed from (first match)")
    ap.add_argument("--kinds", help="comma list of trace kinds to keep (stage,scene,phase,line,voice,present,ui,fx,...)")
    ap.add_argument("--match", help="keep only events whose key matches this regex")
    ap.add_argument("--tol", type=float, default=1.5, help="a delta change above this many seconds is flagged (1.5)")
    ap.add_argument("--all", action="store_true", help="list every pair (default: flagged pairs and every 10th)")
    a = ap.parse_args()
    kinds = set(a.kinds.split(",")) if a.kinds else None
    match = re.compile(a.match) if a.match else None
    # the anchor is looked for among all events, whatever --kinds / --match keep
    ea, ta = keep(anchored(load(a.a, None, None), a.anchor), kinds, match)
    eb, tb = keep(anchored(load(a.b, None, None), a.anchor), kinds, match)
    if not ea or not eb:
        sys.exit("no events (wrong --kinds, or tracing was off?)")
    pairs, only_a, only_b = pair(ea, eb)
    print(f"A: {a.a} ({len(ea)} events, anchor at {ta:.2f})")
    print(f"B: {a.b} ({len(eb)} events, anchor at {tb:.2f})")
    print(f"paired {len(pairs)}, only in A {len(only_a)}, only in B {len(only_b)}\n")
    print(f"{'A':>9} {'B':>9} {'B-A':>7}  event")
    last = None
    for i, ((t1, _, raw), (t2, _, _)) in enumerate(pairs):
        d = t2 - t1
        jump = last is not None and abs(d - last) > a.tol
        if a.all or jump or i % 10 == 0 or i == len(pairs) - 1:
            print(f"{t1:9.2f} {t2:9.2f} {d:+7.2f}{' <' if jump else '  '} {raw[:110]}")
        last = d
    for title, rest in (("only in A", only_a), ("only in B", only_b)):
        if rest:
            print(f"\n{title}:")
            for t, _, raw in rest[:200]:
                print(f"{t:9.2f}  {raw[:120]}")
            if len(rest) > 200:
                print(f"  ... {len(rest) - 200} more")
    return 0


if __name__ == "__main__":
    sys.exit(main())
