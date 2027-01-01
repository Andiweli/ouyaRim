# Runs the converter's questions and its laying out with a made-up Skyrim and a stand-in for the conversion itself.
#   test_converter.py released-converter-dir
import os, shutil, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REL = os.path.abspath(sys.argv[1])
T = tempfile.mkdtemp()
STANDIN = '''
import sys
if __name__ == "__main__":
    import os
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    import convert_all as c
    a = sys.argv[1:]
    out = a[a.index("--out") + 1]
    os.makedirs(out + "/.stages", exist_ok=True)
    print(" ".join(a), file=open(out + "/../args.txt", "w"))
    stop = os.environ.get("T_STOP")
    print("@@ BEGIN 3\\n@@ STAGE 1 3 records x\\n== x\\n@@ DONE records 1\\n@@ STAGE 3 3 pvs x y\\n== y\\n@@ STAGE 2 3 env x\\n@@ SKIP env")
    def put(f, s):
        open(out + "/" + f + ".tmp", "w").write(s); os.replace(out + "/" + f + ".tmp", out + "/" + f)
    files = {"a.osk": "same", "b.osk": os.environ.get("T_B", "one"), "title.oswf": "t"}
    if os.environ.get("T_OLD"): files["old.osk"] = "x"
    for f, s in files.items():
        if not os.path.isfile(out + "/" + f) or open(out + "/" + f).read() != s: put(f, s)
    for s in c.STAGES:
        if s != "pvs" or not stop: open(out + "/.stages/" + s + ".done", "w").write("format %d\\n" % c.STAGE_FORMAT.get(s, 1))
    put("intro.mp4", "film"); put("left.txt", "no")
    put("opensk_manifest.txt", "complete yes\\n" + "".join("file %s %d\\n" % (f, len(s)) for f, s in files.items()) + "extra intro.mp4 4\\n")
    if stop: print("went wrong\\n@@ FAIL pvs LOG\\n@@ END fail"); sys.exit(1)
    print("@@ END ok"); sys.exit(0)
'''


def game(name, se):
    d = os.path.join(T, name, 'Data')
    os.makedirs(d + '/Strings')
    import convert_all
    open(d + ('/Skyrim - Meshes0.bsa' if se else '/Skyrim - Meshes.bsa'), 'w').close()
    for f in convert_all.needed_game_files(d) + ['Skyrim - Voices_de0.bsa' if se else 'Skyrim - Voices.bsa', 'Dawnguard.esm', 'Dawnguard.bsa',
                                                 'Strings/Skyrim_German.STRINGS'] + (['Strings/Skyrim_French.STRINGS'] if se else []):
        open(os.path.join(d, f), 'w').close()
    return d


def run(keys, want, **env):
    p = subprocess.run([sys.executable, T + '/c/ouya/converter.py'], input=keys, text=True, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                       env=dict(os.environ, HOME=T, FFMPEG=sys.executable, **env))
    for w in want:
        assert w in p.stdout, (w, p.stdout)
    assert 'Traceback' not in p.stdout, p.stdout
    return p.stdout


os.makedirs(T + '/c/bin')
os.makedirs(T + '/c/ouya')
shutil.copytree(REL + '/scripts', T + '/c/scripts')
shutil.copy(HERE + '/converter.py', T + '/c/ouya/')
sys.path.insert(0, REL + '/scripts')
import convert_all
for t in convert_all.CONVERTERS:
    open(T + '/c/bin/' + t, 'w').close()
with open(T + '/c/scripts/convert_all.py') as f:
    real = f.read()
with open(T + '/c/scripts/convert_all.py', 'w') as f:
    f.write(STANDIN + real)
old, se = game('old', False), game('se', True)
c = T + '/c/'
args = lambda: open(c + 'args.txt').read()

run('\n', ['not found by itself', 'Stopped.'])
run(os.path.dirname(old) + '\n\n\n', ['Dawnguard', 'about 3.4 GB', 'Step 1 of 3: Items', 'Step 2 of 3: What', '1 of 3 steps were done already', 'Done: 0 MB'], T_OLD='1')
assert sorted(os.listdir(c + 'ouyaRim')) == ['a.osk', 'b.osk', 'intro.mp4', 'old.osk', 'opensk_manifest.txt', 'title.oswf']
assert '--dlc auto' in args() and '--lang German' in args() and '--no-extra' not in args()
assert os.path.samefile(c + 'ouyaRim/a.osk', c + 'Work/a.osk')
os.makedirs(c + 'ouyaRim/saves')
out = run(se + '\n\n2\n2\n', ['Special Edition', 'are in German', '1 = German', '2 = French',  'about 2.8 GB', 'ouyaRim-new-only', 'delete these files', 'old.osk'], T_B='two')
assert 'Weather' not in out  # nothing to do for it
assert '--lang German' in args() and '--dlc none' in args() and '--no-extra-voices' in args()
assert sorted(os.listdir(c + 'ouyaRim-new-only')) == ['b.osk', 'opensk_manifest.txt']
assert open(c + 'ouyaRim/b.osk').read() == 'two' and os.path.isdir(c + 'ouyaRim/saves') and not os.path.exists(c + 'ouyaRim/old.osk')
run(old + '\n\n\n', ['same as before'], T_B='two')
assert not os.path.exists(c + 'ouyaRim-new-only')
shutil.rmtree(c + 'Work')
run(old + '\n\n\n', ['did not finish', 'went wrong', 'LOG'], T_STOP='1')
assert os.path.isfile(c + 'answers.json')
run('2\n', ['tables of what is in view', 'Done: 0 MB'])
run('1\n' + old + '\n\n\n', ['tables of what is in view', 'did not finish'], T_STOP='1')  # the answers went with the end before
out = run('1\n', ['tables of what is in view', 'Done: 0 MB'])
assert 'Your Skyrim has add-ons' not in out and not os.path.exists(c + 'answers.json')
run(old + '\n\n2\n', ['did not finish'], T_STOP='1')
os.remove(c + 'Work/.stages/records.done')
out = run('1\n', ['was stopped before its end', 'German', 'Done: 0 MB'])
assert 'Your Skyrim has add-ons' not in out and '--no-extra-voices' in args()
os.remove(c + 'bin/osk-mesh')
run('', ['osk-mesh', 'virus scanner'])
shutil.rmtree(T)
print('ok')
