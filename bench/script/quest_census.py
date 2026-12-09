#!/usr/bin/env python3
"""Quest census (T-QUEST2, HOST): replays every startable quest of the given EDID prefixes with osk-quest-replay
(simulated player on, frame cap) and summarises started / completed / natural / forced and the first blocking cause
(the static setters of the first stage the replay had to force), plus the unbound Papyrus natives by quest impact.

  python3 bench/script/quest_census.py --replay build/host/bench/script/osk-quest-replay \
      --data ~/OpenSK-Vita-data-helgen --out /path/to/census_dir [--prefixes MQ,MS,...] [--frames 150000] [--jobs 6]

Writes <out>/<EDID>.log per quest, <out>/census.tsv and prints a Markdown summary (tables for BENCHMARK_RESULTS.md).

T-QUEST5 chain mode: --chain MQ101,MQ102A,...,MQ305 replays the quests one after another in one world (each measured
from where the previous one left the game), with the bot walking to every quest speaker (--walk-speakers) and a
--frames cap for the whole chain (default 8,000,000 there). Writes <out>/chain.log and prints one row per quest.
Logs hold only IDs, stage numbers and engine messages; keep them out of the repo anyway (they are regenerated)."""
import argparse
import collections
import concurrent.futures
import os
import re
import subprocess
import sys

DEFAULT_PREFIXES = "MQ,MS,DA,Favor,Freeform,CR,BQ,MGR,TGR,DBSideContract"

RE_HOST = re.compile(r"^HOST replay ([0-9a-f]{8}): (?:started (\d) )?stages (\d+)/(\d+) \(forced \d+\) final (-?\d+) completed (\d)"
                     r".*frame us avg ([\d.]+) p50 \d+ p99 (\d+) max (\d+)")
RE_Q2 = re.compile(r"^HOST replay Q2: natural (\d+) \(strict \d+\), during simulated topic choice (\d+) \(\d+ talks\), "
                   r"forced (\d+)")
RE_FORCE = re.compile(r"replay: forcing (\S+) stage (\d+) \((?:stalled at -?\d+; setters: ([^)]*)|waited on by (\S+))\)")
RE_NATIVE = re.compile(r"unbound native (\S+)")
RE_FRAMES = re.compile(r"replay \S+ \([0-9a-f]{8}\): (\d+) frames")


def run_one(args, form, edid):
    log = os.path.join(args.out, edid + ".log")
    with open(log, "w") as f:
        subprocess.run([args.replay, "--data", args.data, "--quest", "0x" + form, "--frames", str(args.frames)],
                       stdout=f, stderr=subprocess.STDOUT, check=False)
    return parse(log, form, edid, args.frames)


def parse(log, form, edid, cap=0):
    r = {"form": form, "edid": edid, "started": 0, "stages": 0, "done": 0, "completed": 0, "natural": 0, "dialogue": 0,
         "forced": 0, "first": "", "cap": cap, "cause": "", "natives": set(), "avg": 0.0, "p99": 0, "max": 0, "ok": False, "frames": 0}
    with open(log, errors="replace") as f:
        for line in f:
            m = RE_FRAMES.search(line)
            if m:
                r["frames"] = int(m.group(1))
            m = RE_NATIVE.search(line)
            if m:
                r["natives"].add(m.group(1))
            m = RE_FORCE.search(line)
            if m and not r["first"]:
                r["first"] = "%s %s" % (m.group(1), m.group(2))
                r["cause"] = ("quest it waits on (%s)" % m.group(4)) if m.group(4) else (m.group(3) or "?")
            m = RE_HOST.match(line)
            if m:
                r["ok"] = True
                r["done"], r["stages"] = int(m.group(3)), int(m.group(4))
                # started: running at some point after the first frames, or ran any stage (a monitor quest that runs
                # its startup stage and stops within a few frames; older binaries print no "started")
                r["started"] = int((m.group(2) is not None and int(m.group(2)) > 0) or r["done"] > 0)
                r["completed"] = int(m.group(6))
                r["avg"], r["p99"], r["max"] = float(m.group(7)), int(m.group(8)), int(m.group(9))
            m = RE_Q2.match(line)
            if m:
                r["natural"], r["dialogue"] = int(m.group(1)), int(m.group(2))
                r["forced"] = int(m.group(3))
    return r


def status(r):
    if not r["ok"]:
        return "replay failed"
    if r["stages"] == 0:
        return "no stages"
    if not r["started"]:
        return "not started"
    if r["completed"] and r["forced"] == 0:
        return "completed, nothing forced"
    if r["completed"]:
        return "completed with forcing"
    if r["frames"] < r["cap"] - 1:
        return "stopped without completing" + (", nothing forced" if r["forced"] == 0 else " (forced)")
    return "running at the frame cap" + (", nothing forced" if r["forced"] == 0 else " (forced)")


def cause_group(r):
    if not r["first"]:
        return None
    c = r["cause"]
    if c == "none":
        return "no static setter (quickstart / dynamic stage)"
    if c.startswith("quest it waits on"):
        return "a quest it waits on stalled"
    return "setters: " + ",".join(sorted(set(c.split(","))))


RE_CHAIN = re.compile(r"HOST chain ([0-9a-f]{8}) (\S+): natural (\d+) \(strict \d+\), during simulated topic choice (\d+), "
                      r"forced (\d+), final (-?\d+) completed (\d), ended at frame (\d+)")


def chain(args):
    q = args.chain.split(",")
    frames = args.frames if args.frames != 150000 else 8000000
    log = os.path.join(args.out, "chain.log")
    if not args.reparse:
        cmd = [args.replay, "--data", args.data, "--quest", q[0], "--frames", str(frames), "--walk-speakers"]
        for e in q[1:]:
            cmd += ["--then", e]
        with open(log, "w") as f:
            subprocess.run(cmd, stdout=f, stderr=subprocess.STDOUT)
    rows, avg, last = {}, "", {}
    with open(log, errors="replace") as f:
        for line in f:
            m = RE_CHAIN.search(line)
            if m:
                rows[m.group(2)] = m.groups()[2:]
            m = RE_HOST.search(line)
            if m:
                avg = "frame us avg %s p99 %s max %s" % (m.group(7), m.group(8), m.group(9))
                last.update(final=m.group(5), completed=m.group(6))
            m = RE_Q2.search(line)
            if m:
                last.update(natural=m.group(1), dialogue=m.group(2), forced=m.group(3))
            m = RE_FRAMES.search(line)
            if m:
                last["frames"] = m.group(1)
    if q[-1] not in rows and "forced" in last:  # the last quest of the chain is reported as a plain replay
        rows[q[-1]] = (last["natural"], last["dialogue"], last["forced"], last.get("final", "?"), last.get("completed", "?"),
                       "end (cap %s)" % last.get("frames", "?"))
    print("## Chain: %s (cap %d frames, --walk-speakers)\n" % (" -> ".join(q), frames))
    print("| quest | natural | dialogue | forced | final | completed | ended at frame |\n|---|---|---|---|---|---|---|")
    tot = 0
    for e in q:
        m = rows.get(e)
        if not m:
            print("| %s | - | - | - | not reached | - | - |" % e)
            continue
        tot += int(m[2])
        print("| %s | %s | %s | %s | %s | %s | %s |" % ((e,) + tuple(m)))
    print("\nforced in the chain: %d; %s" % (tot, avg))
    return 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--replay", required=True)
    ap.add_argument("--lister", help="replay binary that lists the quests (default --replay; lets an older binary be measured)")
    ap.add_argument("--data", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--prefixes", default=DEFAULT_PREFIXES)
    ap.add_argument("--frames", type=int, default=150000)
    ap.add_argument("--jobs", type=int, default=6)
    ap.add_argument("--reparse", action="store_true", help="only parse existing logs")
    ap.add_argument("--chain", help="comma-separated quest EDIDs replayed as one chain (T-QUEST5)")
    args = ap.parse_args()
    args.data = os.path.join(os.path.expanduser(args.data), "")  # the replay joins the data root without a separator
    os.makedirs(args.out, exist_ok=True)
    if args.chain:
        return chain(args)
    lst = subprocess.run([args.lister or args.replay, "--data", args.data, "--setters", "list:" + args.prefixes],
                         capture_output=True, text=True, check=True).stdout
    quests = [(m.group(1), m.group(2)) for m in re.finditer(r"^quest ([0-9a-f]{8}) (\S+) stages", lst, re.M)]
    if args.reparse:
        res = [parse(os.path.join(args.out, e + ".log"), f, e, args.frames) for f, e in quests
               if os.path.exists(os.path.join(args.out, e + ".log"))]
    else:
        with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as ex:
            res = list(ex.map(lambda q: run_one(args, q[0], q[1]), quests))
    res.sort(key=lambda r: r["edid"].lower())
    with open(os.path.join(args.out, "census.tsv"), "w") as f:
        f.write("edid\tform\tstatus\tstages\tdone\tnatural\tdialogue\tforced\tfirst_forced\tcause\tunbound_natives\tavg_us\tp99_us\tmax_us\n")
        for r in res:
            f.write("\t".join(str(x) for x in (r["edid"], r["form"], status(r), r["stages"], r["done"], r["natural"], r["dialogue"],
                                                r["forced"], r["first"], r["cause"], ",".join(sorted(r["natives"])),
                                                r["avg"], r["p99"], r["max"])) + "\n")
    # summary
    by_status = collections.Counter(status(r) for r in res)
    print("## Census: %d quests (prefixes %s, cap %d frames)\n" % (len(res), args.prefixes, args.frames))
    print("| status | quests |\n|---|---|")
    for k, v in by_status.most_common():
        print("| %s | %d |" % (k, v))
    fam = collections.OrderedDict()
    for r in res:
        p = re.match(r"[A-Za-z]+", r["edid"]).group(0)
        for pre in args.prefixes.split(","):
            if r["edid"].startswith(pre):
                p = pre
        fam.setdefault(p, []).append(r)
    print("\n| family | quests | started | completed | completed, nothing forced | natural stages | dialogue stages | forced stages |")
    print("|---|---|---|---|---|---|---|---|")
    for p, rs in fam.items():
        print("| %s | %d | %d | %d | %d | %d | %d | %d |" % (
            p, len(rs), sum(r["started"] for r in rs), sum(r["completed"] for r in rs),
            sum(1 for r in rs if r["completed"] and r["forced"] == 0 and r["stages"]),
            sum(r["natural"] for r in rs), sum(r["dialogue"] for r in rs), sum(r["forced"] for r in rs)))
    groups = collections.defaultdict(list)
    for r in res:
        g = cause_group(r)
        if g:
            groups[g].append(r)
    print("\n| first blocking cause | quests | forced stages in them | examples |\n|---|---|---|---|")
    for g, rs in sorted(groups.items(), key=lambda kv: -len(kv[1])):
        ex = ", ".join("%s %s" % (r["edid"], r["first"].split()[-1]) for r in rs[:4])
        print("| %s | %d | %d | %s |" % (g, len(rs), sum(r["forced"] for r in rs), ex))
    nat = collections.defaultdict(list)
    for r in res:
        for n in r["natives"]:
            nat[n].append(r)
    # natives every run hits come from the start-game quests, not from the quest replayed: listed apart
    common = sorted(n for n, rs in nat.items() if len(rs) == len(res))
    print("\nUnbound natives hit in every run (start-game quests): %s" % (", ".join(common) or "none"))
    print("\n| unbound native | quests hitting it | of them not completed or forced |\n|---|---|---|")
    rest = [(n, rs) for n, rs in nat.items() if n not in common]
    for n, rs in sorted(rest, key=lambda kv: (-len(kv[1]), kv[0]))[:20]:
        print("| %s | %d | %d |" % (n, len(rs), sum(1 for r in rs if not r["completed"] or r["forced"])))
    worst = sorted(res, key=lambda r: -r["max"])[:5]
    print("\nHOST frame max (parallel runs, %d jobs: noisy): %s" % (args.jobs, ", ".join("%s %d us" % (r["edid"], r["max"]) for r in worst)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
