#!/usr/bin/env python3
"""Every side quest played by the test player in the real game code (osk-sim), nothing started or forced for him.

  scripts/side_quests.py                      what has no result yet, two at a time
  scripts/side_quests.py --only companions,DA05   some lines or quests, again
  scripts/side_quests.py --stuck              again those that did not finish
  scripts/side_quests.py --table              only writes docs/parity/SIDE_QUESTS.md from the results

A line of quests is one game: each goes on from the save its next quest began with (~/.opensk/side/saves), so nothing is played
twice. Results: ~/.opensk/side/results.json, logs: ~/.opensk/side/logs. A run is about half a minute. The saves come from the
owner's game and never go into the repository."""
import argparse, collections, fcntl, json, os, re, shutil, subprocess, sys, time
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SIDE = os.path.expanduser("~/.opensk/side")
START = os.path.expanduser("~/.opensk/saves/after_dragon_rising.sav")
LINES = {  # quests that follow each other (the rest are played one by one)
    "companions": ("Companions", "C00 C01 C02 C03 C04 C05 C06 C06PostQuest"),
    "college": ("College", "MG01 MG02 MG03 MG04 MG05 mg06 MG07 MG08"),
    "thieves": ("Thieves Guild", "TG00 TG01 TG02 TG03 TG04 TG05 TG06 TG07 TG08A TG08B TG09"),
    "brotherhood": ("Dark Brotherhood", "DB01 DB02 DB02a DBSideContract01 DBSideContract02 DBSideContract03 DB03 DB04 DBSideContract04 DBSideContract05 "
                    "DB04a DB05 DB06 DB07 DBSideContract06 DBSideContract07 DBSideContract08 DB08 DBSideContract09 "
                    "DBSideContract10 DBSideContract11 DBSideContract12 DB09 DB10 DB11"),
    "imperial": ("Civil War", "CW00A CW01A CW02A CW03 CWSiegeObj CWPostWhiterunObj CWMission03 CWFortSiegeFort CWMission07 CWMission04 CWFinale CWObj"),
    # his errands in one hold, for a Jarl makes a friend of five people there his Thane (one he cannot do is passed over)
    "hold_reach": ("", "FreeformMarkarthD FreeformMarkarthJ FreeformMarkarthL FreeformMarkarthN FreeformMarkarthO FreeformKolskeggrA FreeformKarthwastenA Favor151 "
                   "FreeformMarkarthM Favor157 FreeformMarkarthE Favor250"),
    "hold_rift": ("", "FreeformRiften01 FreeformRiften02 FreeformRiften03 FreeformRiften04 FreeformRiften05 FreeformRiften06 FreeformRiften07 FreeformRiften08 "
                  "FreeformRiften10 FreeformRiften11 FreeformRiften12 FreeformRiften13 FreeformRiften14 FreeformRiften15 FreeformRiften16 FreeformRiften17 "
                  "FreeformRiften18 FreeformRiften19 FreeformRiften20 FreeformRiften21 FreeformRiften22 FreeformRiften09 FreeformHeartwoodMill FreeformIvarstead02 FreeformRiftenThane"),
    "hold_haafingar": ("", "SolitudeFreeform01 SolitudeFreeform02 SolitudeFreeform03 SolitudeFreeform04 SolitudeFreeform06 SolitudeFreeform07 FreeformDragonBridge01 Favor104 Favor109 Favor252"),
    "hold_whiterun": ("", "FreeformWhiterunQuest01 FreeformWhiterunQuest02 FreeformWhiterunQuest03 FreeformWhiterunQuest04 FreeformWhiterunQuest05 FreeformRiverwood01 RoriksteadFreeform Favor253"),
    "hold_eastmarch": ("", "FreeformWindhelmA FreeformSalviusFarmA Favor019 Favor013 Favor204 FreeformShipsWindhelm FreeformKynesgroveA Favor254"),
    "hold_hjaalmarch": ("", "FreeformMorthalB FreeformStonehillsA MS14 Favor001 Favor255"),
    "hold_pale": ("", "FreeformShipsDawnstar Favor153 Favor205 DA16 Favor256"),
    "hold_winterhold": ("", "FreeformWinterholdA Favor158 Favor018 Favor257"),
    "hold_falkreath": ("", "Favor110 Favor154 FreeformFalkreathQuest01 FreeformFalkreathQuest03 FreeformFalkreathQuest03B Favor258"),
    "stormcloak": ("Civil War", "CW00B CW01B CW02B CW03 CWSiegeObj CWPostWhiterunObj CWMission04 CWFortSiegeFort CWMission07 CWMission03 CWFinale CWObj"),
}

# What only a member can do starts from the save of his line: (its save, the quests' beginnings). First match wins.
AFTER = [
    ("companions/C04", "CR09"),
    ("CR13/end", "CR05 CR08 CR14"),  # (both twins cured: until then they ask for nothing but that)
    ("companions/C03", "CR02 CR04 CR06 CR08 CompanionsRadiantMiscObjective"),  # (no jobs while a quest of the story runs)
    ("companions/end", "CR C00Vilkas CompanionsMisc DA02KillObj"),
    ("college/MG05", "MGR20 MGR01 MGR02 MGR1 MGRAppBrelyna01 MGRAppJzargo01 MGRAppOnmund01 MGRArniel01 MGRRogue"),
    ("college/end", "MGR"),
    ("thieves/TG04", "TGRBE TGRDU TGRFO TGRGF TGRHC TGRNT TGRSL TGTQ TG04 TGLarceny TGCrown"),
    ("thieves/end", "TGFence TGLeadership TGBan TG00M"),
    ("brotherhood/end", "DBRecurring DBrecurring DarkBrotherhoodSanctuaryRepair DBTorture"),
    ("brotherhood/DB03", "DBOlava"),
    ("imperial/end", "CW03 CWM CWO CWR CWS CWF CWC CWP"),
]
SAVE_AT = {}  # {line: "QUEST:stage"}: one more save on the way

# What a quest asks of the player himself: skills no line of quests gives him
SETUP = {q: f";player.advskill {k} 900000" for q, k in dict(MGRitual01="Destruction", MGRitual02="Illusion", MGRitual03="Conjuration", MGRitual04="Restoration", MGRitual05="Alteration").items()}


# (the heads of the four other witches he killed for the Companions and left lying)
SETUP.update({q: ";player.additem 2996f 4" for q in "CR01 CR02 CR04 CR05 CR06 CR07 CR08 CR12 CR13 CR14 CRTwinsPostQuest".split()})


ROUNDS = {"CR13": 2}  # played more than once, and its last save kept for others


def start_of(q):
    for save, names in AFTER:
        if any(q.startswith(n) for n in names.split()):
            return f"{SIDE}/saves/{save}.sav"
    return START


NO_END = set()  # quests that no stage completes: they just stop


def quests():
    """[(quest, group)] of quests.txt: every quest with a journal entry that is not of the main quest"""
    out = []
    for l in open(os.path.join(ROOT, "scripts", "side_quests.txt")):
        l = l.split("#")[0].strip()
        if l.endswith(":"):
            group = l[:-1]
        elif l:
            out += [(q.rstrip("*"), group) for q in l.split()]
            NO_END.update(q.rstrip("*") for q in l.split() if q.endswith("*"))
    return out


def parse(log, line):
    """{quest: {...}} of one run"""
    R, last, cell, on = collections.OrderedDict(), "at the start", "", None
    err, un = collections.Counter(), set()
    def q(n):
        return R.setdefault(n, dict(state="", began="", stages=[], byhand=[], why="", open=[]))
    for l in open(log, errors="replace"):
        if "side:" not in l and "mq:" not in l and "script" not in l and "entered" not in l:
            continue
        m = re.search(r"side: BEGINS (\S+)", l)
        if m:
            x = q(m[1])
            x["began"], x["state"] = x["began"] or last, "" if x["state"] == "ended" else x["state"]
        m = re.search(r"mq: \d+ s (\S+) stage (-?\d+)( completed)?", l)
        if m:
            x = q(m[1])
            if int(m[2]) and int(m[2]) not in x["stages"]:
                x["stages"].append(int(m[2]))
            if m[3]:
                x["state"], x["why"] = "finished", ""
        m = re.search(r"side: OVER (\S+) stage (-?\d+) completed (\d)(?: shown (\d+) open (\d+) completes (\d))?", l)
        if m:
            x = q(m[1])  # (stopped before its end is not finished: a favour whose place he left, a job that was not taken)
            x["state"] = "finished" if m[3] == "1" or m[6] == "0" and m[5] == "0" and m[4] != "0" else "finished" if x["state"] == "finished" else "ended"
            x["why"] = "" if x["state"] == "finished" else f"stopped at stage {m[2]} without being completed"
        m = re.search(r"side: on (\S+) \(stage", l)
        if m:
            on = m[1]
        m = re.search(r"side: (BY HAND.*)", l)
        if m and on:
            q(on)["byhand"].append(m[1][9:160])
        m = re.search(r"mq: TRAVEL to .*?, (\d+) away(.*), (?:(?:no nearer|no path) for|no way there)", l)
        if m and on:
            q(on)["byhand"].append(f"set down{' behind the door' if 'next door' in m[2] else ''} {m[1]} units on: no way there on foot")
        m = re.search(r"side: END (\S+) stage (-?\d+) running (\d): (.*)", l)
        if m and q(m[1])["state"] != "cut":
            q(m[1])["why"] = f"stage {m[2]}, {'running' if m[3] == '1' else 'not running'}: {m[4]}"
        m = re.search(r"side: CUT (\S+) stage (-?\d+): (.*)", l)
        if m and q(m[1])["state"] != "finished":
            q(m[1]).update(state="cut", why=m[3])
        m = re.search(r"side:   open objective (\d+ .*)", l)
        if m and on:
            q(on)["open"].append(m[1])
        m = re.search(r"mq: to \w+ \((.*?)\): (.*) \(topic", l) or re.search(r"side: ((?:walk|use|take|visit|kill|loot|give|break|leave|wait|talk).*)", l) or re.search(r"(entered (?:interior|world) \w+)", l)
        if m:
            last = f'told {m[1]} {m[2]}' if m.re.groups == 2 else m[1]
        m = re.search(r"W script error: (.*?)(?: on \w+/\d+)?$", l)
        if m:
            err[m[1]] += 1
        m = re.search(r"script: unbound native (\S+)", l)
        if m:
            un.add(m[1])
    return R, err, un


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("--sim", default=f"{ROOT}/build/host/engine/app/osk-sim")
    a.add_argument("--data", default=os.environ.get("OSK_PLAY_DATA") or os.path.expanduser("~/OpenSK-Vita-data-v15"))
    a.add_argument("--only", default="")
    a.add_argument("--stuck", action="store_true")
    a.add_argument("--single", action="store_true", help="none of the lines")
    a.add_argument("--table", action="store_true")
    a.add_argument("--fresh", action="store_true", help="a line from its beginning, not from the save of the quest it stopped in")
    a.add_argument("--from", dest="start", default="", help="a line on from this quest (its save), whatever the results say")
    a.add_argument("--jobs", type=int, default=2)
    a.add_argument("--frames", type=int, default=200000)
    a.add_argument("--tries", type=int, default=1, help="again when it did not finish by itself, from the same save")
    a.add_argument("--level", type=int, default=30)
    o = a.parse_args()
    for d in ("logs", "saves"):
        os.makedirs(f"{SIDE}/{d}", exist_ok=True)
    rf = f"{SIDE}/results.json"
    res = json.load(open(rf)) if os.path.exists(rf) else {}
    allq = quests()
    if not o.table:
        inline = {q: n for n, (_, l) in LINES.items() for q in l.split()}
        want = [w for w in o.only.split(",") if w]
        todo = []
        for n, (_, l) in LINES.items():
            if n in want or not want and not o.single and any(q not in res or o.stuck and res[q]["state"] != "finished" for q in l.split()):
                todo.append((n, l.split()))
        for q, g in allq:
            if q in want or not want and q not in inline and (q not in res or o.stuck and res[q]["state"] != "finished"):
                todo.append((q, [q]))
        run_all(o, todo, res, rf)
    table(res, allq)


def good(r):
    """3 finished by himself, 2 with a hand, 1 begun, 0 not even that"""
    return 0 if not r or r["state"] == "not begun" else 1 if r["state"] != "finished" else 2 if r["byhand"] else 3


def run_all(o, todo, res, rf):
    sim = shutil.copy(o.sim, f"{SIDE}/osk-sim-{os.getpid()}")
    rev = subprocess.run(["git", "-C", ROOT, "rev-parse", "--short", "HEAD"], capture_output=True, text=True).stdout.strip()
    tried, mine = collections.Counter(), set()  # how often each was played; whose results are of this run
    live, t0, lock = [], time.time(), open(rf + ".lock", "w")
    while todo or live:
        while todo and len(live) < o.jobs:
            busy = {x[0] for x in todo} | {x[0] for x in live}  # (first the lines whose saves others start from)
            i = next((i for i, x in enumerate(todo) if len(x[1]) > 1 or start_of(x[0]).split("/")[-2] not in busy - {x[0]}), None)
            if i is None:
                break
            n, line = todo.pop(i)
            sv, first = START if len(line) > 1 else start_of(n), 0
            if not os.path.exists(sv):
                print(f"{n}: no {sv} yet (its line has not come that far), from the general save", flush=True)
                sv = START
            if len(line) > 1 and not o.fresh:  # (on from the last quest of the line that has a save and is not finished)
                while o.start in line and first < line.index(o.start) and os.path.exists(f"{SIDE}/saves/{n}/{o.start}.sav"):
                    first = line.index(o.start)
                while o.start not in line and first < len(line) - 1 and (good(res.get(line[first])) == 3 if tried[n] else res.get(line[first], {}).get("state") == "finished") and os.path.exists(f"{SIDE}/saves/{n}/{line[first + 1]}.sav"):
                    first += 1
                if first:
                    sv = f"{SIDE}/saves/{n}/{line[first]}.sav"
            d = f"{SIDE}/saves/{n}"
            os.makedirs(d, exist_ok=True)
            log = f"{SIDE}/logs/{n}.log"
            env = dict(os.environ, OSK_BOT="mq:" + ",".join(line[first:]), OSK_VISUAL_TIMEOUT_S="0.05", OSK_CONSOLE_LATE=f"30:player.setlevel {o.level - 1};player.advskill Smithing 60000;player.additem f 5000;player.additem 139ad 1;player.additem 139bf 200" + SETUP.get(n, ""))
            if n.startswith("hold_"):
                env["OSK_SIDE_SKIP"] = "1"
            if n in ROUNDS:
                env["OSK_SIDE_ROUNDS"] = str(ROUNDS[n])
            if len(line) > 1 or n in ROUNDS:
                env["OSK_MQ_SAVES"] = d + "/new"
                env["OSK_MQ_SAVE_AT"] = SAVE_AT.get(n, "")
                shutil.rmtree(d + "/new", ignore_errors=True)
                os.makedirs(d + "/new")
            p = subprocess.Popen([sim, "--data", o.data.rstrip("/") + "/", "--load", sv, "--frames", str(o.frames * (3 if len(line) > 1 else 1)), "--fast", "--audio-volume", "0"],
                                 stdout=open(log, "w"), stderr=subprocess.STDOUT, env=env, stdin=subprocess.DEVNULL)
            live.append((n, line, first, d, log, p, time.time()))
        time.sleep(0.2)
        for x in live[:]:
            n, line, first, d, log, p, t = x
            if p.poll() is None:
                if time.time() - t < 300 * (3 if len(line) > 1 else 1):
                    continue
                p.terminate(), p.wait()
            live.remove(x)
            R, err, un = parse(log, line)
            fcntl.flock(lock, fcntl.LOCK_EX)  # (another run of this script may have added to them)
            res.clear()
            res.update(json.load(open(rf)) if os.path.exists(rf) else {})
            crash = p.returncode not in (0, None, -15)
            f = f"{d}/new/end.sav"
            if os.path.exists(f) and good(R.get(line[-1])) >= 2 and not (os.path.exists(f"{d}/end.sav") and tried[n] and good(res.get(line[-1])) > good(R.get(line[-1]))):
                os.replace(f, f"{d}/end.sav")
            f = f"{d}/new/{SAVE_AT.get(n, '').replace(':', '_')}.sav"
            if os.path.exists(f):
                os.replace(f, f"{d}/{os.path.basename(f)}")
            for q in line[first:]:
                r = R.get(q, dict(state="", began="", stages=[], byhand=[], why="", open=[]))
                r["state"] = r["state"] or ("stuck" if r["stages"] or r["began"] else "not begun")
                if crash and r["state"] != "finished":
                    r["why"] = f"CRASH (exit {p.returncode}) " + r["why"]
                r.update(rev=rev, log=os.path.basename(log), errors=dict(err.most_common(6)), unbound=sorted(un))
                if q not in mine or good(r) >= good(res.get(q)):
                    res[q] = r
                mine.add(q)
                f = f"{d}/new/{q}.sav"
                if os.path.exists(f):
                    os.replace(f, f"{d}/{q}.sav")
            for q, r in R.items():  # (others that finished on the way count too)
                if q not in line and r["state"] == "finished" and res.get(q, {}).get("state") != "finished":
                    r.update(rev=rev, log=os.path.basename(log), errors={}, unbound=[])
                    res[q] = r
            tried[n] += 1
            if tried[n] < o.tries and any(good(res.get(q)) < 3 and res[q]["state"] != "cut" for q in line):
                todo.append((n, line))
            json.dump(res, open(rf + ".new", "w"), indent=1)
            os.replace(rf + ".new", rf)
            fcntl.flock(lock, fcntl.LOCK_UN)
            show = [q for q in line[first:]]
            print(f"{time.time() - t0:5.0f} s  {time.time() - t:3.0f} s  " + "; ".join(f"{q} {res[q]['state']}" + (f" [{len(res[q]['byhand'])} by hand]" if res[q]["byhand"] else "") +
                  (f" ({res[q]['why']})" if res[q]["why"] and res[q]["state"] != "finished" else "") for q in show if res[q]["state"] != "not begun" or len(line) == 1 or res[q]["why"]), flush=True)
    os.remove(sim)


def table(res, allq):
    g = collections.OrderedDict()
    for q, group in allq:
        g.setdefault(group, []).append(q)
    n = collections.Counter(res.get(q, {}).get("state", "not played") for q, _ in allq)
    helped = sum(bool(res.get(q, {}).get("byhand")) for q, _ in allq if res.get(q, {}).get("state") == "finished")
    out = ["# Side quests in the test player", "",
           "Written by `scripts/side_quests.py` (osk-sim, the whole game code on the computer). Nothing is ever started or forced for the player.",
           "*finished*: from its own start to its end. *finished, helped*: the same, but he could not do one thing himself (press a thing he never had",
           "under the crosshair, get through to somebody, find the way on foot), so it was done for him; that is not counted as finished.", "",
           f"**{n['finished'] - helped} of {len(allq)} finish by themselves**, {helped} with a hand, {n['stuck'] + n['ended']} stop on the way, {n['not begun']} do not begin, {n['not played']} not played yet.", ""]
    for group, qs in g.items():
        ok = [q for q in qs if res.get(q, {}).get("state") == "finished" and not res[q]["byhand"]]
        out += [f"## {group}: {len(ok)} of {len(qs)}", "", "| quest | state | stages | reason |", "|---|---|---|---|"]
        for q in qs:
            r = res.get(q)
            if not r:
                out.append(f"| {q} | not played | | |")
                continue
            st = r["state"] + (", helped" if r["byhand"] and r["state"] == "finished" else "")
            why = r["byhand"][0] if st.endswith("helped") else "" if r["state"] == "finished" else r["why"] + ("; open: " + "; ".join(x.split(" ")[0] for x in r["open"][:3]) if r["open"] else "")
            out.append(f"| {q} | {st} | {' '.join(map(str, r['stages']))} | {why.replace('|', '/')} |")
        out.append("")
    os.makedirs(f"{ROOT}/docs/parity", exist_ok=True)
    open(f"{ROOT}/docs/parity/SIDE_QUESTS.md", "w").write("\n".join(out))
    print(out[7])


if __name__ == "__main__":
    sys.exit(main())
