#!/usr/bin/env python3
"""Reads every book, note and spell tome of the game in the running game and compares what comes of it with its record.

  scripts/books_sweep.py --exe build/host/tests/world_sweep [--data DIR] [--save FILE] [--out DIR] [--only 0001AFBF,..] [--all]

One line for each that does not open, has no pages, stays open, raises another skill than its record says or raises it twice; a
spell tome has to be gone afterwards. Scripts on a book (quests that begin with it) are listed with --all.
"""
import argparse, os, re, struct, subprocess, sys, tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from things_sweep import ESM, ROOT, records


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--exe", default="build/host/tests/world_sweep")
    ap.add_argument("--data", default=str(Path.home() / "OpenSK-Vita-data"))
    ap.add_argument("--esm", default=str(ESM))
    ap.add_argument("--save", default="")
    ap.add_argument("--out", default="")
    ap.add_argument("--only", default="")
    ap.add_argument("--all", action="store_true")
    a = ap.parse_args()
    out = Path(a.out or tempfile.mkdtemp(prefix="books_"))
    out.mkdir(parents=True, exist_ok=True)
    books = {}
    for _, form, _, fs in records(a.esm, (b"BOOK",)):
        d = dict(fs)
        flags, teaches = d[b"DATA"][0], struct.unpack_from("<I", d[b"DATA"], 4)[0]
        books[form] = (flags, teaches, struct.unpack("<I", d[b"DESC"])[0], b"VMAD" in d, d[b"EDID"].split(b"\0")[0].decode())
    only = {int(x, 16) for x in a.only.split(",") if x}
    lst = out / "books.txt"
    lst.write_text("".join(f"{f:08X}\n" for f in books if not only or f in only))
    places = out / "places.txt"
    places.write_text("I 000133C6 -255 -380 8 0 RiverwoodSleepingGiantInn\n")
    cmd = [a.exe, "--data", a.data.rstrip("/") + "/", "--places", str(places)] + (["--save", a.save] if a.save else [])
    with open(out / "log.txt", "w") as log:
        subprocess.run(cmd, stdout=log, stderr=subprocess.STDOUT, env=dict(os.environ, OSK_SWEEP_BOOKS=str(lst)))
    names = re.findall(r'"(\w+)"', re.search(r"osk_av_names\[OSK_AV_NAMED_COUNT\] = \{(.*?)\};", (ROOT / "shared/include/osk/actor_values.h").read_text(), re.S)[1])
    n = bad = 0
    for line in open(out / "log.txt", errors="replace"):
        if not line.startswith("BOOK\t"): continue
        _, form, up, pages, turns, gain, has, shut, again, lost, blank, tags = line.rstrip("\n").split("\t")
        flags, teaches, text, scripts, ed = books[int(form, 16)]
        n += 1
        say = []
        if flags & 4:
            if int(up): say.append("a spell tome, but it opens")
            if int(has): say.append("is not gone")
        else:
            if text and not int(up): say.append("does not open")
            if int(up) and not int(pages): say.append("no pages")
            if int(has) != 1: say.append(f"has {has}")
        if int(lost): say.append(f"{lost} pictures missing")
        if int(blank): say.append("nothing on its pages")
        if int(tags): say.append("names not filled in")
        if not int(shut): say.append("stays open")
        want = f"{names[teaches]}+1" if flags & 1 else ""
        if gain != want: say.append(f"skill {want or 'none'}, got {gain or 'none'}")
        if again: say.append(f"the second time {again}")
        if say or a.all:
            bad += 1
            print(f"{form} {ed}{' [scripts]' if scripts else ''}: {'; '.join(say) or 'fine'}   | {pages} pages, {turns} turns")
    print(f"{bad} to look at of {n} (asked for {len(lst.read_text().splitlines())}); log in {out}")


if __name__ == "__main__":
    main()
