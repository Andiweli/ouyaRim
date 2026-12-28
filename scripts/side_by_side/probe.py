"""The probe: a watcher for each actor or thing, which writes down what it does whenever that changes, and one quest per scene."""
import math

from papyrus import Id, Script, plugin

WATCHERS = 24
# what the player of the original has on it in a game begun from its console (the record "Player" and its outfit); ours is given the same
WEARS = ("12e4d", "12e4b", "12e49", "12e46", "13790")
OWNS = [(f, 1) for f in WEARS] + [("a", 10), ("1397e", 1), ("3b562", 1), ("1397d", 23), ("1d4ec", 2), ("f", 140), ("3eadd", 5), ("12eb6", 1), ("3eae0", 5),
                                  ("39b4a", 2), ("3eae5", 5), ("3eb2a", 1), ("3eb33", 1), ("12eb7", 1), ("f86fe", 1)]
# animation events a graph gives off when it does the thing (the scripts' RegisterForAnimationEvent); what a fact shows as well (drawn,
# staggering) is not among them: our table holds 96, six for each of sixteen actors
EVENTS = "weaponSwing HitFrame staggerStop bowDrawn arrowRelease GetUpEnd".split()
GRAPH = "IsAttacking IsStaggering IsRecoiling".split()  # (every creature's graph has these)


def watcher(n):
    s = Script(n, "OSKWatch")
    ref, act, label, last, on, zero = (s.var("ObjectReference", "ref"), s.var("Actor", "act"), s.var("String", "label"), s.var("String", "last"),
                                       s.var("Bool", "on"), s.var("Float", "zero"))
    quest = Id("self", "OSKWatch")
    f = s.fn("Begin", [("ObjectReference", "r"), ("String", "name"), ("Float", "t")])
    r, name, t = f.params
    f.set(ref, r)
    f.set(act, f.cast(r, "Actor"))
    f.set(label, name), f.set(zero, t), f.set(last, ""), f.set(on, True)
    for e in EVENTS:
        f.call(quest, "RegisterForAnimationEvent", r, e)
    f.call(quest, "RegisterForSingleUpdate", 0.05)
    f = s.fn("Finish")
    f.set(on, False)
    for e in EVENTS:
        f.call(quest, "UnregisterForAnimationEvent", ref, e)
    f = s.fn("OnAnimationEvent", [("ObjectReference", "src"), ("String", "ev")])
    f.stat("Debug", "Trace", f.cat("OSK E ", f.op("fsub", f.stat("Utility", "GetCurrentRealTime"), zero, "Float"), " ", label, " ", f.params[1]), 0)
    f = s.fn("OnUpdate")
    f.label("again")
    f.jump("end", on, False)
    line = f.local("String")
    f.set(line, "")

    def fact(key, v):
        f.emit("strcat", line, line, " " + key + "=")
        f.emit("strcat", line, line, f.to(v, "String"))
    fact("ref", f.call(ref, "GetFormID")), fact("there", f.call(ref, "Is3DLoaded"))
    fact("x", f.cast(f.call(ref, "GetPositionX"), "Int")), fact("y", f.cast(f.call(ref, "GetPositionY"), "Int"))
    fact("z", f.cast(f.call(ref, "GetPositionZ"), "Int"))
    f.jump("actor", f.op("cmp_eq", act, None, "Bool"), False)
    fact("open", f.call(ref, "GetOpenState")), fact("lock", f.call(ref, "IsLocked"))
    f.jump("say")
    f.label("actor")
    for key, fn in (("dead", "IsDead"), ("combat", "GetCombatState"), ("drawn", "IsWeaponDrawn"), ("sneak", "IsSneaking"), ("down", "IsBleedingOut"),
                    ("sit", "GetSitState"), ("sleep", "GetSleepState"), ("fly", "GetFlyingState"), ("runs", "IsRunning"), ("alert", "IsAlerted"),
                    ("mate", "IsPlayerTeammate"), ("ordered", "IsCommandedActor"), ("rides", "IsOnMount"), ("out", "IsUnconscious"), ("ghost", "IsGhost")):
        fact(key, f.call(act, fn))
    fact("right", f.call(act, "GetEquippedItemType", 1)), fact("left", f.call(act, "GetEquippedItemType", 0))
    fact("hp", f.cast(f.op("fmul", f.call(act, "GetActorValuePercentage", "Health"), 100.0, "Float"), "Int"))
    for g in GRAPH:
        fact(g, f.call(ref, "GetAnimationVariableBool", g))
    f.label("say")
    f.jump("same", f.op("cmp_eq", line, last, "Bool"))
    f.set(last, line)
    f.stat("Debug", "Trace", f.cat("OSK F ", f.op("fsub", f.stat("Utility", "GetCurrentRealTime"), zero, "Float"), " ", label, line), 0)
    f.label("same")
    f.stat("Utility", "Wait", 0.1)
    f.jump("again")
    f.label("end")
    return s


class Scene:
    """What the scenes file builds a scene with. Actors and things have a label; the same label is used in the report. "@label" as
    an argument is that one, "@player" the player; a form is an editor id ("form:IronSword") or a number."""

    def __init__(self, natives, name, ids):
        self.name, self.ids = name, ids
        self.s = Script(natives, "OSKScene_" + name)
        self.w = [self.s.prop("OSKWatch", f"W{i}") for i in range(WATCHERS)]
        self.zero = self.s.var("Float", "zero")
        me = Id("self", self.s.name)
        f = self.s.fn("OnInit")  # (it also comes when the game begins, for a quest that has not)
        f.jump("no", f.call(me, "IsRunning"), False)
        f.call(me, "RegisterForSingleUpdate", 0.5)
        f.label("no")
        self.f = f = self.s.fn("OnUpdate")
        self.player = f.stat("Game", "GetPlayer")
        f.set(self.zero, f.stat("Utility", "GetCurrentRealTime"))
        self.used, self.watched, self.who, self.made = 0, [], {"player": self.player}, []

    def begin(self, name):
        self.say("scene " + name)

    def over(self):
        """what the scene made goes away, for the next"""
        for i in self.watched:
            self.f.call(self.w[i], "Finish")
        for r in self.made:
            self.f.call(r, "Disable", False)
        self.wait(1.5)
        self.watched, self.who, self.made = [], {"player": self.player}, []

    def say(self, *parts):
        f = self.f
        n = len(f.taken)
        f.stat("Debug", "Trace", f.cat("OSK S ", f.op("fsub", f.stat("Utility", "GetCurrentRealTime"), self.zero, "Float"), " ", *parts), 0)
        f.give_back(n)

    def step(self, name, t=0.0):
        self.say("step " + name)
        if t:
            self.wait(t)

    def wait(self, t):
        self.f.stat("Utility", "Wait", float(t))

    def id(self, form):
        if isinstance(form, str):
            if form.lower() not in self.ids:
                raise SystemExit(f"side_by_side: scene {self.name}: no editor id {form}")
            form = self.ids[form.lower()]
        return form

    def form(self, form, t="Form"):
        return self.f.cast(self.f.stat("Game", "GetForm", self.id(form)), t)

    def arg(self, x):
        if isinstance(x, str) and x.startswith("@"):
            return self.who[x[1:]]
        return self.form(x[5:]) if isinstance(x, str) and x.startswith("form:") else x

    def watch(self, label):
        i = self.used % WATCHERS
        self.f.call(self.w[i], "Begin", self.who[label], label, self.zero)
        self.watched.append(i)
        self.used += 1

    def ref(self, label, form, t="Actor", watch=True):
        """a placed one"""
        self.who[label] = self.form(form, t)
        if watch:
            self.watch(label)

    def spawn(self, label, base, dx, dy, dz=10.0, watch=True, t="Actor", tame=False):
        """a new one, so far from the player (east, north)"""
        f = self.f
        r = f.call(self.player, "PlaceAtMe", self.form(base), 1, True, True)
        f.call(r, "MoveTo", self.player, float(dx), float(dy), float(dz), False)
        self.made.append(r)
        self.who[label] = f.cast(r, t) if t != "ObjectReference" else r
        if tame:  # before it sees anybody
            self.tame(label)
        f.call(r, "Enable", False)
        if watch:
            self.watch(label)

    def ring(self, who, radius, watch=True, tame=False):
        """[(label, base)] before the player (he looks north): our simulator does not move what nobody sees"""
        for i, (label, base) in enumerate(who):
            w = math.radians((i - (len(who) - 1) / 2) * min(100 / len(who), 20))
            self.spawn(label, base, radius * math.sin(w), radius * math.cos(w), 30.0, watch, tame=tame)

    def tame(self, *labels):
        """they belong to nobody and start no fight by themselves"""
        for n in labels:
            self.do(n, "RemoveFromAllFactions"), self.do(n, "SetActorValue", "Aggression", 0.0), self.do(n, "StopCombat")

    def do(self, label, fn, *a):
        n = len(self.f.taken)
        r = self.f.call(self.who[label], fn, *map(self.arg, a))
        self.f.give_back(n, r)
        return r

    def cast(self, spell, source, target):
        n = len(self.f.taken)
        self.f.call(self.form(spell, "Spell"), "Cast", self.who[source], self.who[target])
        self.f.give_back(n)

    def hurl(self, spell, target):
        """the player's spell, let go two steps before the target and at it (the player's own casts go where the player looks)"""
        f = self.f
        n = len(f.taken)
        m = f.call(self.who[target], "PlaceAtMe", self.form("XMarker"), 1, False, False)
        f.call(m, "MoveTo", self.who[target], 0.0, -160.0, 90.0, False)
        f.call(self.form(spell, "Spell"), "RemoteCast", m, self.player, self.who[target])
        f.give_back(n)

    def ask(self, label, fn, *a, name=""):
        """writes down what it answers"""
        n = len(self.f.taken)
        self.say("ask ", label, ".", name or (fn + (":" + str(a[0]).replace("form:", "") if a and a[0] is not None else "")).replace(" ", "_"), "=", self.do(label, fn, *a))
        self.f.give_back(n)

    def end(self):
        self.say("end " + self.name)
        return self.s


class Def:
    """a run of the table: where it plays, and the scenes it plays one after another"""

    def __init__(self, name, place, *fns):
        self.name, self.place, self.fns = name, place, fns

    def keys(self):
        """for the original: from the main menu to the place, then the scene (~/.opensk/original/gen.py)"""
        go, _, x, y, z, yaw = self.place
        out = ["typ('`'); t+=30", f"typ({go!r}+'\\n'); wait(24)"]
        cmds = ["tgm", "player.setlevel 30", "set gamehour to 12", "fw 81a"]
        cmds += [f"player.setpos x {x}", f"player.setpos y {y}", f"player.setpos z {z}", f"player.setangle z {yaw}"]
        return "\n".join(out + [f"cons({cmds!r}); wait(3)", f"cons([{'startquest OSKScene' + self.name!r}])", "wait(400)"]) + "\n"

    def steps(self, limit):
        """for ours (engine/app/app_script.c)"""
        _, world, x, y, z, yaw = self.place
        go = f"go {world:x} {x} {y} {z} {yaw * 0.01745329:.3f}"
        dressed = ["player.removeallitems", *(f"player.additem {f} {n}" for f, n in OWNS), *(f"player.equipitem {f}" for f in WEARS)]
        return "\n".join(["limit 60", "wait 2", "console tgm", go, "wait 5", *("console " + c for c in (*dressed, "player.setlevel 30", "set gamehour to 12", "fw 81a")),
                          "wait 3", "console startquest OSKScene" + self.name, f"wait {limit - 20}", "quit"]) + "\n"


def build(natives, scenes, ids, out):
    """out/scripts/*.pex and out/OSKCheck.esp; scenes: [Def]"""
    import os
    os.makedirs(out + "/scripts", exist_ok=True)
    scripts, quests = [watcher(natives)], [(f"OSKWatch{i}", "OSKWatch", {}) for i in range(WATCHERS)]
    for d in scenes:
        name = d.name
        s = Scene(natives, name, ids)
        for fn in d.fns:
            s.begin(fn.__name__)
            fn(s)
            s.over()
        scripts.append(s.end())
        quests.append(("OSKScene" + name, "OSKScene_" + name, {f"W{i}": i for i in range(WATCHERS)}))
    paths = []
    for s in scripts:
        paths.append(f"{out}/scripts/{s.name}.pex")
        open(paths[-1], "wb").write(s.bytes())
    open(out + "/OSKCheck.esp", "wb").write(plugin(quests))
    return paths
