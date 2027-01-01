#!/usr/bin/env python3
"""scripts/convert_all.py runs its stages side by side: what waits for what, what is made again, and what a failure or a stop leaves."""
import inspect
import os
import re
import sys
import tempfile
import threading
import time
import unittest
from contextlib import redirect_stderr, redirect_stdout
from io import StringIO

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "scripts"))
import convert_all as c  # noqa: E402


class Fake(c.Converter):
    """a converter whose stages only write their files and say when they ran"""

    def __init__(self, out, fail=(), slow=()):
        super().__init__({"data": "", "out": out, "bin": "", "lists": "", "view": "", "ffmpeg": "", "lang": "English", "extra_voices": True,
                          "threads": 0, "gate": c.Gate(4, 4000)})
        self.fail, self.slow, self.times, self.lock = fail, slow, {}, threading.Lock()

    def __getattribute__(self, name):
        if not name.startswith("stage_"):
            return super().__getattribute__(name)
        s = name[6:]

        def stage():
            t = time.time()
            if s == "actors":
                self.ready("bodies")
                self.wait_stage("records")
            if s == "relayout":
                self.paks_free()
            time.sleep(0.03 if s in self.slow else 0.002)
            if s in self.fail:
                raise c.StageFail(3)
            for f in c.stage_outs(s):
                with open(self.o(f), "w") as o:
                    o.write(s)
            with self.lock:
                self.times[s] = (t, time.time())
        return stage


def done_before(s):
    """the stages that have ended, all of them and not only a part, when s begins"""
    parts = [w.split(":")[0] for w in c.WAITS[s]]
    return {w for w in c.WAITS[s] if ":" not in w}.union(*map(done_before, parts))


class Schedule(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.out = self.dir.name
        for d in (".stages", "logs", ".work"):
            os.makedirs(os.path.join(self.out, d))

    def tearDown(self):
        self.dir.cleanup()

    def run_all(self, stages=None, redo=(), **how):
        conv = Fake(self.out, **how)
        run = c.Run(conv, stages or c.STAGES, set(redo), os.path.join(self.out, ".stages"), lambda: [], lambda: None, True, time.time())
        said, err = StringIO(), StringIO()
        with redirect_stdout(said), redirect_stderr(err):
            ok = run.all()
        return ok, conv.times, said.getvalue()

    def marks(self):
        return {f[:-5] for f in os.listdir(os.path.join(self.out, ".stages"))}

    def test_table(self):
        self.assertEqual(set(c.WAITS), set(c.STAGES))
        for s in c.STAGES:
            c.before(s)  # (a circle would never end)
            asked = {x for x in c.STAGES if c.Run.must_redo(s, {x})}
            self.assertLessEqual(asked, done_before(s), f"{s} asks whether these ran without waiting for them")
        said = set(re.findall(r'ready\("([^"]+)"\)', inspect.getsource(c.Converter)))
        for w in {w for s in c.STAGES for w in c.WAITS[s] if ":" in w}:
            stage, part = w.split(":")
            body = inspect.getsource(getattr(c.Converter, "stage_" + stage)) + (inspect.getsource(c.Converter.world_passes) if "world" in stage else "")
            self.assertTrue(part in said or f'"{part}"' in body or f'"{part}.osk"' in body, w)

    def test_order(self):
        ok, times, said = self.run_all(slow=("records", "world", "doors", "pvs"))
        self.assertTrue(ok)
        self.assertEqual(set(times), set(c.STAGES))
        self.assertEqual(self.marks(), set(c.STAGES))
        for s in c.STAGES:
            for w in c.WAITS[s]:
                self.assertTrue(":" in w or times[w][1] <= times[s][0], f"{s} began before {w} was done")
        self.assertEqual(said.count("@@ DONE"), len(c.STAGES))
        ok, times, said = self.run_all()
        self.assertTrue(ok)
        self.assertEqual(times, {})
        self.assertEqual(said.count("@@ SKIP"), len(c.STAGES))

    def test_redo(self):
        self.run_all()
        ok, times, _ = self.run_all(redo=["doors"])
        self.assertTrue(ok)
        self.assertEqual(set(times), {"doors", "meshes", "waters", "wardrobe", "worldmap", "lodsnow", "actorlod", "relayout", "textail", "atsolid"})

    def test_failure(self):
        ok, times, said = self.run_all(fail=("meshes",))
        self.assertFalse(ok)
        self.assertIn("@@ FAIL meshes", said)
        self.assertTrue(said.rstrip().endswith("@@ END fail"))
        self.assertTrue({"world2", "relayout", "pvs"}.isdisjoint(self.marks()))
        ok, times, _ = self.run_all()  # goes on where it stopped
        self.assertTrue(ok)
        self.assertIn("meshes", times)
        self.assertNotIn("world", times)
        # a stage made again takes the marks of what follows from it along, even when the run ends there
        self.run_all(redo=["meshes"], fail=("meshes",))
        self.assertTrue({"meshes", "relayout", "textail", "atsolid"}.isdisjoint(self.marks()))

    def test_gate(self):
        g, got, lock = c.Gate(4, 1000), [], threading.Lock()

        def take(name, rank, mb):
            held = g.enter(rank, mb)
            with lock:
                got.append(name)
            return held
        first = g.enter(0, 700)
        big = threading.Thread(target=lambda: g.leave(take("big", 1, 900)))
        big.start()
        time.sleep(0.05)
        self.assertEqual(got, [])
        g.leave(take("small", 2, 200))  # goes ahead of the one there is no room for
        self.assertEqual(got, ["small"])
        g.leave(first)
        big.join(5)
        self.assertEqual(got, ["small", "big"])
        g.leave(g.enter(0, 5000))  # more than there is: alone, but it runs

    def test_only(self):
        ok, times, _ = self.run_all(stages=["relayout"])
        self.assertTrue(ok)
        self.assertEqual(set(times), {"relayout"})


class LineEnds(unittest.TestCase):
    """The tools read their lists byte for byte: with Windows' line ends they look for "skeleton.hkx\\r"."""

    def test_dlc_lists(self):
        lists = os.path.join(os.path.dirname(os.path.abspath(c.__file__)), "..", "tools", "oskc", "lists")
        old = os.environ.get("OSKC_PLUGINS")
        os.environ["OSKC_PLUGINS"] = "Skyrim.esm,Update.esm,Dawnguard.esm,HearthFires.esm,Dragonborn.esm"
        try:
            with tempfile.TemporaryDirectory() as out:
                conv = Fake(out)
                conv.lists = lists
                for name in sorted(os.listdir(os.path.join(lists, "dlc"))):
                    made = conv.list_of(name, out)
                    self.assertNotEqual(made, os.path.join(lists, name))
                    with open(made, "rb") as f:
                        text = f.read()
                    self.assertNotIn(b"\r", text, name)
                    self.assertTrue(text.endswith(b"\n"), name)
        finally:
            os.environ.pop("OSKC_PLUGINS") if old is None else os.environ.__setitem__("OSKC_PLUGINS", old)

    def test_every_text_file(self):
        with open(c.__file__, encoding="utf-8") as f:
            for n, line in enumerate(f, 1):
                if re.search(r"""open\(.*["'](w|a|x)t?["']""", line):
                    self.assertIn("newline=", line, f"convert_all.py:{n}")


if __name__ == "__main__":
    unittest.main()
