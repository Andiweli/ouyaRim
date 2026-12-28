#!/usr/bin/env python3
"""Plays the same scripted scenes in the original game and in ours and shows what differs (docs/audit/SIDE_BY_SIDE.md).

  scripts/side_by_side.py [--data DIR] [--scenes a,b] [--again original|ours|both] [--all]

A scene (scripts/side_by_side/scenes.py) is made into a Papyrus script; both games run that same script, which acts and writes
down what each actor and thing does. Logs and the differences land in build/side_by_side/. exit 1: a difference that is not in
scripts/side_by_side/known.txt."""
import argparse
import hashlib
import os
import pickle
import re
import shutil
import signal
import struct
import subprocess
import sys
import time
import zlib
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(HERE, "side_by_side"))
import compare  # noqa: E402
import papyrus  # noqa: E402
import probe  # noqa: E402

GAME = os.path.expanduser("~/Library/Application Support/Steam/steamapps/common/Skyrim/Data")
APP = os.path.expanduser("~/Applications/Skyrim.app/Contents")
TOOLS = os.path.expanduser("~/.opensk/original")
OUT = os.path.join(ROOT, "build", "side_by_side")


def original_runs():
    """whoever started it, and from whichever folder (run.sh starts it as ./Skyrim)"""
    return subprocess.run(["pgrep", "-x", "Skyrim"], capture_output=True).returncode == 0


def editor_ids(out):
    """editor id -> form of everything in the masters (kept in OUT, made once)"""
    p = out + "/ids.pickle"
    if os.path.isfile(p):
        return pickle.load(open(p, "rb"))
    ids = {}
    for index, name in enumerate(("Skyrim.esm", "Update.esm")):
        d = open(GAME + "/" + name, "rb").read()
        todo = [(0, len(d))]
        while todo:
            at, end = todo.pop()
            while at < end:
                size, flags, form = struct.unpack_from("<III", d, at + 4)
                if d[at:at + 4] == b"GRUP":
                    todo.append((at + 24, at + size))
                    at += size
                    continue
                b = d[at + 24:at + 24 + size]
                if flags & 0x40000:
                    b = zlib.decompress(b[4:])
                if b[:4] == b"EDID":
                    ids[b[6:6 + struct.unpack_from("<H", b, 4)[0]].rstrip(b"\0").decode("cp1252").lower()] = form
                at += 24 + size
    pickle.dump(ids, open(p, "wb"))
    return ids


def make(scenes, out, natives):
    ids = editor_ids(out)
    pex = probe.build(natives, scenes, ids, out + "/probe")
    return pex


def key_of(name, out):
    """what a run plays: the original's log is of use while this is the same"""
    h = hashlib.sha1()
    for n in ("OSKWatch", "OSKScene_" + name):
        h.update(open(f"{out}/probe/scripts/{n}.pex", "rb").read())
    return h.hexdigest()


def is_fresh(name, out):
    try:
        return os.path.isfile(f"{out}/{name}.original.log") and open(f"{out}/{name}.original.key").read() == key_of(name, out)
    except FileNotFoundError:
        return False


def link(src, dst, own=()):
    """dst: everything of src by links, but its own files"""
    os.makedirs(dst, exist_ok=True)
    for n in os.listdir(src):
        if n not in own and not os.path.lexists(dst + "/" + n):
            os.symlink(src + "/" + n, dst + "/" + n)


def original_ready(out, pex):
    root, user = out + "/original/root", out + "/original/user"
    link(APP + "/Resources/GameData", root, ("Data",))
    link(APP + "/Resources/GameData/Data", root + "/Data", ("Scripts",))
    os.makedirs(root + "/Data/Scripts", exist_ok=True)
    for f in os.listdir(root + "/Data/Scripts"):
        os.remove(root + "/Data/Scripts/" + f)
    for p in pex:
        shutil.copy(p, root + "/Data/Scripts/")
    shutil.copy(out + "/probe/OSKCheck.esp", root + "/Data/OSKCheck.esp")
    docs = user + "/My Games/Skyrim"
    if not os.path.isdir(user):
        shutil.copytree(TOOLS + "/user", user, ignore=shutil.ignore_patterns("*.ess*"))
    os.makedirs(docs + "/Logs/Script", exist_ok=True)
    open(user + "/LocalAppData/Skyrim/plugins.txt", "w").write("OSKCheck.esp\r\n")
    return root, user


def play_original(scene, out, limit, again=True):
    root, user = out + "/original/root", out + "/original/user"
    while original_runs():
        print("  the original is running already: waiting")
        time.sleep(5)
    log = user + "/My Games/Skyrim/Logs/Script/Papyrus.0.log"
    if os.path.exists(log):
        os.remove(log)
    keys = out + "/original/keys.txt"
    src = out + "/original/keys.py"
    open(src, "w").write(scene.keys())
    subprocess.run([sys.executable, "-I", TOOLS + "/gen.py", keys, src], check=True, stdout=subprocess.DEVNULL)
    env = dict(os.environ, FNV_HEADLESS="1", FNV_STDERR="1", SKYRIM_SKIP_LAUNCHER="1", FNV_SKIP_LAUNCHER="1", SKYRIM_STEAM_DISABLE="1",
               FNV_STEAM_DISABLE="1", SKYRIM_ROOT=root, SKYRIM_USER_DIR=user, FNV_USER_DIR=user, SKYRIM_OUTPUT_WIDTH="960", SKYRIM_OUTPUT_HEIGHT="544",
               FNV_OUTPUT_WIDTH="960", FNV_OUTPUT_HEIGHT="544", SKYRIM_RENDER_SCALE="100", SKYRIM_AA="off", FNV_MAX_FPS="60", SKYRIM_FOV="65",
               FNV_MTLD3D_CACHE_DIR=out + "/original", FNV_MTLD3D_LOG_DIR=out + "/original", FNV_INPUT_SCRIPT=keys, FNV_DUMP_DIR=out + "/original",
               FNV_QUIT_AFTER=str(limit), FNV_RENDERER="legacy", DYLD_INSERT_LIBRARIES=TOOLS + "/mute.dylib")
    run = open(out + f"/original/{scene.name}.run.log", "w")
    p = subprocess.Popen([APP + "/MacOS/Skyrim"], cwd=APP + "/MacOS", env=env, stdout=run, stderr=subprocess.STDOUT)
    t0 = time.time()
    try:
        while p.poll() is None and time.time() - t0 < limit:
            time.sleep(1)
            if os.path.exists(log) and f" end {scene.name}" in open(log, errors="replace").read():
                break
    finally:
        if p.poll() is None:
            p.send_signal(signal.SIGTERM)
            try:
                p.wait(5)
            except subprocess.TimeoutExpired:
                p.kill()
    text = open(log, errors="replace").read() if os.path.exists(log) else ""
    ended = f" end {scene.name}" in text
    if not ended and " step " not in text and again:  # it can crash while it starts
        return play_original(scene, out, limit, False)
    open(f"{out}/{scene.name}.original.log", "w").write(text)
    if ended:
        open(f"{out}/{scene.name}.original.key", "w").write(key_of(scene.name, out))
    return "ended" if ended else "DID NOT END", time.time() - t0


def ours_ready(out, data, pex):
    d, plugins = out + "/ours/data", out + "/ours/plugins"
    own = ("records.osk", "actor_records.osk", "scripts.osk", "actors_static.osk", "actors_static_tex.osk")
    link(GAME, plugins, ("OSKCheck.esp",))
    shutil.copy(out + "/probe/OSKCheck.esp", plugins + "/OSKCheck.esp")
    link(os.path.abspath(data), d, own + ("records_report.txt", "scripts_report.txt"))
    tools = ROOT + "/build/host/tools/oskc/"
    env = dict(os.environ, OSKC_PLUGINS="Skyrim.esm,Update.esm,OSKCheck.esp")
    tmp = out + "/ours/new"
    os.makedirs(tmp, exist_ok=True)
    also = [x for p in pex for x in ("--also", p)]
    jobs = [subprocess.Popen(a, env=env, stdout=open(f"{out}/ours/convert{i}.log", "w"), stderr=subprocess.STDOUT) for i, a in enumerate((
        [tools + "osk-records", "--lang", "english", "--data", plugins, "--out", tmp + "/records.osk", "--no-keep-existing", "--allow-drop"],
        [tools + "osk-script", "convert", "--data", plugins, "--out", tmp + "/scripts.osk", *also]))]
    if any([j.wait() for j in jobs]):
        raise SystemExit("side_by_side: the probe could not be converted, see " + out + "/ours/convert*.log")
    with open(out + "/ours/convert2.log", "w") as f:  # (what people hold: its list comes with the records)
        subprocess.run([tools + "osk-mesh", "--outdir", tmp, "--data", GAME, "--list", tmp + "/actors_static_needed.txt", "--variants", tmp + "/actors_variants.txt",
                        "--out", tmp + "/actors_static.osk", "--textures", "--tex-out", tmp + "/actors_static_tex.osk"], stdout=f, stderr=subprocess.STDOUT)
    for n in own:
        os.replace(tmp + "/" + n, d + "/" + n)
    return d + "/"


def play_ours(scene, out, data, save, limit):
    steps = out + f"/ours/{scene.name}.txt"
    open(steps, "w").write(scene.steps(limit))
    env = dict(os.environ, OSK_SIM_SCRIPT=steps, OSK_FACTS=os.environ.get("OSK_FACTS", "1"))
    t0 = time.time()
    log = f"{out}/{scene.name}.ours.log"
    with open(log, "w") as f:
        rc = subprocess.run([ROOT + "/build/host/engine/app/osk-sim", "--data", data, "--load", save, "--frames", str(60 * limit), "--fast", "--still",
                             "--audio-volume", "0"], env=env, stdout=f, stderr=subprocess.STDOUT, timeout=300).returncode
    text = open(log, errors="replace").read()
    return ("ended" if f" end {scene.name}" in text else "DID NOT END") + (f" (exit {rc})" if rc else ""), time.time() - t0


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("--data", default=os.environ.get("OSK_DATA", ROOT + "/data"))
    a.add_argument("--save", default=OUT + "/start.sav", help="our game begins from it (any save after the opening)")
    a.add_argument("--scenes", default="")
    a.add_argument("--again", choices=("original", "ours", "both"), default="ours", help="which game plays: the original's logs are kept while its scene is the same")
    a.add_argument("--all", action="store_true", help="also show the differences that are known")
    a.add_argument("--limit", type=int, default=170)
    a.add_argument("--compare", action="store_true", help="only compare the logs that are there")
    o = a.parse_args()
    os.makedirs(OUT, exist_ok=True)
    if not o.compare and o.again != "original" and not os.path.isfile(o.save):
        raise SystemExit(f"side_by_side: no save to start from: copy any of ours, made after the opening, to {OUT}/start.sav, or name it with --save")
    known, before = os.path.join(HERE, "side_by_side", "known.txt"), None
    import scenes as table
    want = [x for x in o.scenes.split(",") if x] or list(table.SCENES)
    scenes = [probe.Def(n, *table.SCENES[n]) for n in want]
    if not o.compare:
        natives = papyrus.Natives(ROOT + "/build/host/tools/oskc/osk-script", GAME)
        pex = make([probe.Def(n, *v) for n, v in table.SCENES.items()], OUT, natives)
        if o.again != "ours" or not all(is_fresh(s.name, OUT) for s in scenes):
            original_ready(OUT, pex)
            for s in scenes:
                if o.again != "ours" or not is_fresh(s.name, OUT):
                    print("original", s.name, "%s, %.0f s" % play_original(s, OUT, o.limit), flush=True)
        if o.again != "original":
            data = ours_ready(OUT, o.data, pex)

            def play(which):
                with ThreadPoolExecutor(2) as pool:  # (no more than two at a time: other checkouts use this computer too)
                    for s, r in zip(which, pool.map(lambda s: play_ours(s, OUT, data, o.save, o.limit), which)):
                        print("ours    ", s.name, "%s, %.0f s" % r, flush=True)
            play(scenes)
            before = compare.unknown(OUT, want, known)
            if before:  # fights and who walks where differ from run to run: only what comes again is told
                play([s for s in scenes if s.name in before])
    return compare.report(OUT, want, known, o.all, before)


if __name__ == "__main__":
    sys.exit(main())
