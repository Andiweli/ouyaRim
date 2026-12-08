// Synthetic Skyrim .pex writer for tests (owner S). Builds big-endian PEX v3.1 bytes from a tiny object model so
// reader/compiler/VM tests never need Bethesda data.
#pragma once

#include <osk/types.h>

#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace pexb {

struct V {
    u8 t = 0;  // 0 none 1 ident 2 string 3 int 4 float 5 bool
    std::string s;
    s32 i = 0;
    f32 f = 0;
};
inline V I(const std::string &s) { V v; v.t = 1; v.s = s; return v; }
inline V S(const std::string &s) { V v; v.t = 2; v.s = s; return v; }
inline V N(s32 i) { V v; v.t = 3; v.i = i; return v; }
inline V F(f32 f) { V v; v.t = 4; v.f = f; return v; }
inline V B(bool b) { V v; v.t = 5; v.i = b; return v; }
inline V None() { return V(); }

struct Ins {
    u8 op;
    std::vector<V> args;
    std::vector<V> var;
    bool has_var = false;
};
inline Ins op(u8 o, std::vector<V> a) { return Ins{o, std::move(a), {}, false}; }
inline Ins call(u8 o, std::vector<V> a, std::vector<V> v) { return Ins{o, std::move(a), std::move(v), true}; }

struct Fn {
    std::string name, ret = "None";
    u8 flags = 0;  // 1 global 2 native
    std::vector<std::pair<std::string, std::string>> params, locals;  // (type, name)
    std::vector<Ins> code;
};
struct State {
    std::string name;
    std::vector<Fn> fns;
};
struct Var {
    std::string type, name;
    V init;
};
struct Prop {
    std::string type, name;
    u8 flags = 7;
    std::string autovar;
    Fn get, set;
};
struct Obj {
    std::string name, parent, auto_state;
    std::vector<Var> vars;
    std::vector<Prop> props;
    std::vector<State> states;
};

class Writer {
public:
    std::vector<u8> build(const Obj &o) {
        // collect strings first (string table precedes everything)
        body_.clear();
        str(o.name); str(o.parent); str(o.auto_state); str("");
        std::vector<u8> obj = object(o);
        std::vector<u8> out;
        auto p32 = [&](u32 v) { for (int k = 3; k >= 0; k--) out.push_back((u8)(v >> (k * 8))); };
        auto p16 = [&](u16 v) { out.push_back((u8)(v >> 8)); out.push_back((u8)v); };
        auto pw = [&](const std::string &s) { p16((u16)s.size()); out.insert(out.end(), s.begin(), s.end()); };
        p32(0xFA57C0DEu);
        out.push_back(3); out.push_back(1); p16(1);
        p32(0); p32(1234);  // compile time
        pw(o.name + ".psc"); pw("test"); pw("host");
        p16((u16)strs_.size());
        for (auto &s : strs_) pw(s);
        out.push_back(0);  // no debug info
        p16(0);            // user flags
        p16(1);            // one object
        out.insert(out.end(), obj.begin(), obj.end());
        return out;
    }

private:
    u16 str(const std::string &s) {
        auto it = idx_.find(s);
        if (it != idx_.end()) return it->second;
        u16 i = (u16)strs_.size();
        strs_.push_back(s);
        idx_[s] = i;
        return i;
    }
    static void p16(std::vector<u8> &b, u16 v) { b.push_back((u8)(v >> 8)); b.push_back((u8)v); }
    static void p32(std::vector<u8> &b, u32 v) { for (int k = 3; k >= 0; k--) b.push_back((u8)(v >> (k * 8))); }
    void val(std::vector<u8> &b, const V &v) {
        b.push_back(v.t);
        switch (v.t) {
        case 1: case 2: p16(b, str(v.s)); break;
        case 3: p32(b, (u32)v.i); break;
        case 4: { u32 x; std::memcpy(&x, &v.f, 4); p32(b, x); break; }
        case 5: b.push_back((u8)v.i); break;
        }
    }
    void fn(std::vector<u8> &b, const Fn &f) {
        p16(b, str(f.ret)); p16(b, str("")); p32(b, 0); b.push_back(f.flags);
        p16(b, (u16)f.params.size());
        for (auto &p : f.params) { p16(b, str(p.second)); p16(b, str(p.first)); }
        p16(b, (u16)f.locals.size());
        for (auto &p : f.locals) { p16(b, str(p.second)); p16(b, str(p.first)); }
        p16(b, (u16)f.code.size());
        for (auto &in : f.code) {
            b.push_back(in.op);
            for (auto &a : in.args) val(b, a);
            if (in.has_var) {
                val(b, N((s32)in.var.size()));
                for (auto &a : in.var) val(b, a);
            }
        }
    }
    std::vector<u8> object(const Obj &o) {
        std::vector<u8> b;
        p16(b, str(o.name));
        std::vector<u8> d;
        p16(d, str(o.parent)); p16(d, str("")); p32(d, 0); p16(d, str(o.auto_state));
        p16(d, (u16)o.vars.size());
        for (auto &v : o.vars) { p16(d, str(v.name)); p16(d, str(v.type)); p32(d, 0); val(d, v.init); }
        p16(d, (u16)o.props.size());
        for (auto &p : o.props) {
            p16(d, str(p.name)); p16(d, str(p.type)); p16(d, str("")); p32(d, 0); d.push_back(p.flags);
            if (p.flags & 4) p16(d, str(p.autovar));
            else {
                if (p.flags & 1) fn(d, p.get);
                if (p.flags & 2) fn(d, p.set);
            }
        }
        p16(d, (u16)o.states.size());
        for (auto &s : o.states) {
            p16(d, str(s.name));
            p16(d, (u16)s.fns.size());
            for (auto &f : s.fns) { p16(d, str(f.name)); fn(d, f); }
        }
        p32(b, (u32)(d.size() + 4));
        b.insert(b.end(), d.begin(), d.end());
        return b;
    }
    std::vector<std::string> strs_;
    std::map<std::string, u16> idx_;
    std::vector<u8> body_;
};

}  // namespace pexb
