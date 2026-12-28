"""Writes compiled Papyrus (.pex) and a small plugin (.esp) that starts it: what the side-by-side check runs in both games.

Nothing of the game is in here. The signatures of the natives are read from the user's own scripts at run time
(osk-script dump), so a wrong name or a wrong number of arguments is found while the probe is made, not in the game."""
import re
import struct
import subprocess

OPS = {n: i for i, n in enumerate("nop iadd fadd isub fsub imul fmul idiv fdiv imod not ineg fneg assign cast cmp_eq cmp_lt cmp_le "
                                  "cmp_gt cmp_ge jmp jmpt jmpf callmethod callparent callstatic return strcat propget propset".split())}


class Id(str):
    """a variable (a plain str is a string literal); t: its type"""
    t = ""

    def __new__(cls, name, t):
        o = str.__new__(cls, name)
        o.t = t
        return o


class Natives:
    """what each class can do: name -> (return type, [parameter types], is it global), with its parents'"""

    def __init__(self, tool, data):
        self.tool, self.data, self.c = tool, data, {}

    def add(self, cls, parent, fns):
        self.c[cls.lower()] = (parent.lower(), fns)

    def cls(self, name):
        name = name.lower()
        if name not in self.c:
            t = subprocess.run([self.tool, "dump", "--data", self.data, name], capture_output=True, text=True).stdout
            head = re.search(r"^object \S+ extends (\S*)", t, re.M)
            if not head:
                raise SystemExit(f"side_by_side: no script named {name} in the game's data")
            fns = {}
            for m in re.finditer(r"^  function (\S+)\((.*)\) -> (\S+) flags=(\d+)", t, re.M):
                fns[m[1].lower()] = (m[3], [p.split()[0] for p in m[2].split(", ") if p.strip()], int(m[4]) & 1)
            self.c[name] = (head[1].lower() if head[1] != "auto_state=" else "", fns)
        return self.c[name]

    def find(self, cls, fn):
        c = cls.lower()
        while c:
            parent, fns = self.cls(c)
            if fn.lower() in fns:
                return fns[fn.lower()]
            c = parent
        raise SystemExit(f"side_by_side: {cls} has no function {fn}")


class Fn:
    def __init__(self, script, name, params=(), ret="None"):
        self.s, self.name, self.params, self.ret = script, name, [Id(n, t) for t, n in params], ret
        self.locals, self.code, self.free, self.taken = [], [], {}, []
        self.none = self.local("None", "::nonevar")

    def local(self, t, name=None):
        if not name and self.free.get(t.lower()):
            self.taken.append(self.free[t.lower()].pop())
            return self.taken[-1]
        v = Id(name or f"::temp{len(self.locals)}", t)
        self.locals.append(v)
        if not name:
            self.taken.append(v)
        return v

    def give_back(self, since, keep=None):
        """what was taken since then (len(taken) at that time) may be used again: a thread of ours has room for 512 values"""
        for v in self.taken[since:]:
            if v is not keep:
                self.free.setdefault(v.t.lower(), []).append(v)
        self.taken[since:] = [keep] if keep is not None and any(v is keep for v in self.taken[since:]) else []

    def emit(self, op, *a, var=None):
        self.code.append([op, list(a), var])

    # expressions --------------------------------------------------------------------------------------------------
    def to(self, v, t):
        if not isinstance(v, Id):
            if t.lower() == "float" and isinstance(v, int) and not isinstance(v, bool):
                return float(v)
            if t.lower() == "string" and not isinstance(v, str):
                return str(v)
            return v
        return v if v.t.lower() == t.lower() else self.cast(v, t)

    def cast(self, v, t):
        r = self.local(t)
        self.emit("cast", r, v)
        return r

    def set(self, var, v):
        self.emit("assign", var, self.to(v, var.t))

    def call(self, obj, fn, *a):
        ret, want, _ = self.s.n.find(obj.t if obj != "self" else self.s.name, fn)
        return self._call("callmethod", (Id(fn, ""), obj), fn, ret, want, a)

    def stat(self, cls, fn, *a):
        ret, want, _ = self.s.n.find(cls, fn)
        return self._call("callstatic", (Id(cls, ""), Id(fn, "")), fn, ret, want, a)

    def _call(self, op, head, fn, ret, want, a):
        if len(a) != len(want):
            raise SystemExit(f"side_by_side: {fn} takes {len(want)} arguments ({', '.join(want)}), not {len(a)}")
        a = [self.to(v, t) for v, t in zip(a, want)]
        r = self.none if ret.lower() == "none" else self.local(ret)
        self.emit(op, *head, r, var=a)
        return r

    def op(self, op, a, b, t):
        r = self.local(t)
        self.emit(op, r, a, b)
        return r

    def cat(self, *parts):
        r = self.local("String")
        self.set(r, "")
        for p in parts:
            self.emit("strcat", r, r, self.to(p, "String"))
        return r

    # flow ---------------------------------------------------------------------------------------------------------
    def label(self, name):
        self.code.append(["label", [name], None])

    def jump(self, name, when=None, on=True):
        self.emit("jmp" if when is None else "jmpt" if on else "jmpf", *([] if when is None else [when]), "@" + name)


class Script:
    def __init__(self, natives, name, parent="Quest"):
        self.n, self.name, self.parent, self.vars, self.props, self.fns = natives, name, parent, [], [], []

    def var(self, t, name):
        v = Id("::" + name + "_var", t)
        self.vars.append(v)
        return v

    def prop(self, t, name):
        self.props.append((t, name))
        return self.var(t, name)

    def fn(self, name, params=(), ret="None"):
        f = Fn(self, name, params, ret)
        self.fns.append(f)
        self.n.add(self.name, self.parent, {g.name.lower(): (g.ret, [p.t for p in g.params], 0) for g in self.fns})
        return f

    def bytes(self):
        strings = {}

        def s(x):
            return struct.pack(">H", strings.setdefault(x, len(strings)))

        def value(v):
            if v is None:
                return b"\0"
            if isinstance(v, Id):
                return b"\1" + s(str(v))
            if isinstance(v, str):
                return b"\2" + s(v)
            if isinstance(v, bool):
                return b"\5" + bytes([v])
            if isinstance(v, int):
                return b"\3" + struct.pack(">i", v)
            return b"\4" + struct.pack(">f", v)

        def function(f):
            at, code = {}, []
            for op, a, var in f.code:
                if op == "label":
                    at[a[0]] = len(code)
                else:
                    code.append((op, a, var))
            o = s(f.ret) + s("") + struct.pack(">IB", 0, 0)
            for lst in (f.params, f.locals):
                o += struct.pack(">H", len(lst)) + b"".join(s(str(v)) + s(v.t) for v in lst)
            o += struct.pack(">H", len(code) + 1)
            for i, (op, a, var) in enumerate(code):
                o += bytes([OPS[op]])
                for v in a:
                    o += value(at[v[1:]] - i if isinstance(v, str) and not isinstance(v, Id) and op.startswith("jmp") else v)
                if var is not None:
                    o += value(len(var)) + b"".join(value(v) for v in var)
            return o + bytes([OPS["return"]]) + value(None)

        obj = s(self.parent) + s("") + struct.pack(">I", 0) + s("")
        obj += struct.pack(">H", len(self.vars))
        for v in self.vars:
            obj += s(str(v)) + s(v.t) + struct.pack(">I", 0) + value({"int": 0, "float": 0.0, "bool": False, "string": ""}.get(v.t.lower()))
        obj += struct.pack(">H", len(self.props))
        for t, name in self.props:
            obj += s(name) + s(t) + s("") + struct.pack(">IB", 0, 7) + s("::" + name + "_var")
        obj += struct.pack(">H", 1) + s("") + struct.pack(">H", len(self.fns)) + b"".join(s(f.name) + function(f) for f in self.fns)
        body = struct.pack(">H", 1) + s(self.name) + struct.pack(">I", len(obj) + 4) + obj
        head = struct.pack(">IBBHQ", 0xFA57C0DE, 3, 1, 1, 0) + b"".join(struct.pack(">H", len(x)) + x for x in (self.name.encode() + b".psc", b"", b""))
        table = struct.pack(">H", len(strings)) + b"".join(struct.pack(">H", len(x.encode())) + x.encode() for x in strings)
        return head + table + b"\0" + struct.pack(">H", 0) + body


# the plugin -------------------------------------------------------------------------------------------------------
def _sub(tag, data):
    return tag + struct.pack("<H", len(data)) + data


def _record(tag, form, data, flags=0):
    return tag + struct.pack("<IIIIHH", len(data), flags, form, 0, 40, 0) + data


def plugin(quests):
    """quests: [(editor id, script, {property: own quest number})]; the forms are 0x800 and on, after Skyrim.esm and Update.esm"""
    def w(x):
        return struct.pack("<H", len(x)) + x.encode()

    out = b""
    for i, (edid, script, props) in enumerate(quests):
        vmad = struct.pack("<hhH", 5, 2, 1) + w(script) + b"\0" + struct.pack("<H", len(props))
        for name, q in props.items():
            vmad += w(name) + b"\1\1" + struct.pack("<HhI", 0, -1, 0x02000800 + q)
        vmad += b"\2" + struct.pack("<H", 0) + w("") + struct.pack("<H", 0)
        data = _sub(b"EDID", edid.encode() + b"\0") + _sub(b"VMAD", vmad) + _sub(b"FULL", edid.encode() + b"\0")
        data += _sub(b"DNAM", struct.pack("<HBBII", 0, 0, 0, 0, 0)) + _sub(b"NEXT", b"") + _sub(b"ANAM", struct.pack("<I", 0))
        out += _record(b"QUST", 0x02000800 + i, data)
    head = _sub(b"HEDR", struct.pack("<fII", 1.7, len(quests) + 1, 0x800 + len(quests)))
    for m in (b"Skyrim.esm", b"Update.esm"):
        head += _sub(b"MAST", m + b"\0") + _sub(b"DATA", struct.pack("<Q", 0))
    return _record(b"TES4", 0, head) + b"GRUP" + struct.pack("<I4sIII", len(out) + 24, b"QUST", 0, 0, 0) + out
