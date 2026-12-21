#!/usr/bin/env python3
"""Reference pictures from the real Skyrim LE (~/Applications/Skyrim.app) at 960x544, headless and muted.

Each stop boots the game straight into a cell (Skyrim.ini sStartingCell, no intro), types console lines
(FNV_INPUT_SCRIPT key taps on the console) and saves the frames given as PNGs (taken from the run's recording):

  scripts/skyrim_ref.py --out DIR STOPFILE
  STOPFILE: one stop a line, fields split by " | ":
     NAME | STARTING_CELL | console line; console line; ... [| frames=F1,F2]
  e.g.  sky_haven | SkyHavenTemple | tm; player.setpos x 100; player.setangle z 90 | frames=900

Console lines are typed in order once the cell is in (frame 420 by default, --start). "tm" hides the HUD.
Lower-case letters, digits, space . - _ = , / are typed; nothing else. The pictures land in DIR/NAME_FRAME.png.
Never commit them (Bethesda-derived images). Sound is off (bEnableAudio=0, master volume 0).
"""
from __future__ import annotations

import argparse
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

SKYRIM_APP = Path.home() / "Applications" / "Skyrim.app" / "Contents" / "MacOS" / "Skyrim"
SRC_USER = Path.home() / "OpenSK-Vita-shots" / "release_1_0_audit" / "skyrim_ref" / "_user"

DIK = {c: 2 + i for i, c in enumerate("123456789")}
DIK.update({"0": 11, "-": 12, "=": 13, " ": 57, ",": 51, ".": 52, "/": 53, ";": 39, "'": 40})
for row, start in (("qwertyuiop", 16), ("asdfghjkl", 30), ("zxcvbnm", 44)):
    DIK.update({c: start + i for i, c in enumerate(row)})
SHIFTED = {"_": 12, '"': 40}
CONSOLE, ENTER, LSHIFT = 41, 28, 42


def script_for(lines: list[str], start: int, frames: list[int], step: int = 3) -> tuple[str, int]:
    ev = []
    f = start
    ev.append(f"{f} tap {CONSOLE}")
    f += 20
    for line in lines:
        for ch in line.lower():
            if ch in SHIFTED:
                ev.append(f"{f} down {LSHIFT}")
                ev.append(f"{f + 1} tap {SHIFTED[ch]}")
                ev.append(f"{f + 2} up {LSHIFT}")
                f += step + 2
                continue
            if ch not in DIK:
                raise SystemExit(f"cannot type {ch!r} in {line!r}")
            ev.append(f"{f} tap {DIK[ch]}")
            f += step
        ev.append(f"{f} tap {ENTER}")
        f += 15
    ev.append(f"{f} tap {CONSOLE}")
    f += 10
    last = max([f + 60] + [x + 10 for x in frames])
    ev.append(f"{last} quit")
    return "\n".join(ev) + "\n", f


def prep_user(user_dir: Path, cell: str) -> None:
    if not user_dir.exists():
        shutil.copytree(SRC_USER, user_dir)
    ini = user_dir / "My Games" / "Skyrim" / "Skyrim.ini"
    txt = ini.read_text(errors="replace")
    txt = re.sub(r"^sStartingCell=.*$", f"sStartingCell={cell}", txt, flags=re.M)
    if "bEnableAudio" not in txt:
        txt += "\n[Audio]\nbEnableAudio=0\n"
    ini.write_text(txt)
    prefs = user_dir / "My Games" / "Skyrim" / "SkyrimPrefs.ini"
    p = prefs.read_text(errors="replace")
    p = re.sub(r"fAudioMasterVolume\s*=\s*[0-9.]+", "fAudioMasterVolume=0.0000", p)
    prefs.write_text(p)


def run_stop(out: Path, name: str, cell: str, lines: list[str], frames: list[int], start: int) -> list[Path]:
    work = out / f"_{name}"
    work.mkdir(parents=True, exist_ok=True)
    prep_user(work / "user", cell)
    text, typed_end = script_for(lines, start, frames)
    frames = [max(fr, typed_end + 30) for fr in frames]
    (work / "input.script").write_text(text)
    env = dict(os.environ, SKYRIM_USER_DIR=str(work / "user"), SKYRIM_SKIP_LAUNCHER="1", FNV_HEADLESS="1",
               FNV_STDERR="1", SKYRIM_OUTPUT_WIDTH="960", SKYRIM_OUTPUT_HEIGHT="544", SKYRIM_RENDER_SCALE="100",
               SKYRIM_UPSCALER="bilinear", SKYRIM_AA="0", SKYRIM_SHARPNESS="0", FNV_RECORD=str(work / "rec.mp4"),
               FNV_RECORD_SIZE="960x544", FNV_INPUT_SCRIPT=str(work / "input.script"), FNV_QUIT_AFTER="240")
    with open(work / "run.log", "w") as lf:
        subprocess.run([str(SKYRIM_APP)], cwd=str(work), env=env, stdout=lf, stderr=subprocess.STDOUT, timeout=300)
    # FNV_DUMP_FRAMES writes nothing in this build: the pictures are frames of the recording (one a game frame)
    res = []
    for fr in frames:
        dst = out / f"{name}_{fr}.png"
        subprocess.run(["ffmpeg", "-loglevel", "error", "-y", "-i", str(work / "rec.mp4"), "-vf", f"select=eq(n\\,{fr})",
                        "-frames:v", "1", str(dst)], capture_output=True)
        if dst.is_file():
            res.append(dst)
    return res


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("stops")
    ap.add_argument("--out", required=True)
    ap.add_argument("--start", type=int, default=420, help="frame at which typing starts")
    ap.add_argument("--only", help="run only the stops whose name contains this")
    a = ap.parse_args()
    if not SKYRIM_APP.is_file():
        print(f"no Skyrim.app at {SKYRIM_APP}", file=sys.stderr)
        return 2
    out = Path(a.out)
    out.mkdir(parents=True, exist_ok=True)
    for raw in Path(a.stops).read_text().splitlines():
        raw = raw.strip()
        if not raw or raw.startswith("#"):
            continue
        parts = [p.strip() for p in raw.split(" | ")]
        name, cell = parts[0], parts[1]
        if a.only and a.only not in name:
            continue
        lines, frames = [], [900]
        for p in parts[2:]:
            if p.startswith("frames="):
                frames = [int(x) for x in p[7:].split(",")]
            else:
                lines += [x.strip() for x in p.split(";") if x.strip()]
        got = run_stop(out, name, cell, lines, frames, a.start)
        print(f"{name}: {', '.join(str(g) for g in got) or 'NO PICTURE (see ' + str(out / ('_' + name) / 'run.log') + ')'}",
              flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
