// Papyrus .pex -> OSK runtime image compiler. Owner: S. See script_compile.h / docs/script/script_format.h.
#include "script_compile.h"

#include <algorithm>
#include <cstring>
#include <functional>
#include <stdexcept>

namespace script {

u32 NameTable::intern(const std::string &s) {
    std::string l = pex::lower(s);
    auto it = ids.find(l);
    if (it != ids.end()) return it->second;
    u32 id = (u32)names.size();
    names.push_back(l);
    ids.emplace(l, id);
    return id;
}

u32 NameTable::find(const std::string &s) const {
    auto it = ids.find(pex::lower(s));
    return it == ids.end() ? OSK_SCR_NONE : it->second;
}

void Compiler::add(std::unique_ptr<pex::File> f) { files_.push_back(std::move(f)); }

ClassInfo *Compiler::find_class(const std::string &lname) const {
    auto it = by_name_.find(lname);
    return it == by_name_.end() ? nullptr : it->second;
}

int Compiler::compute_var_base(ClassInfo &c, int depth) {
    if (c.var_base >= 0) return c.var_base;
    if (depth > 64) return c.var_base = 0;
    int base = 0;
    if (c.parent) base = compute_var_base(*c.parent, depth + 1) + (int)c.parent->obj->vars.size();
    return c.var_base = base;
}

static bool is_fragment_name(const std::string &l) {
    return l.rfind("qf_", 0) == 0 || l.rfind("tif_", 0) == 0 || l.rfind("pf_", 0) == 0 || l.rfind("sf_", 0) == 0 ||
           l.rfind("prkf_", 0) == 0;
}

static u8 basic_type(const std::string &l) {
    if (l == "int") return OSK_SCR_T_INT;
    if (l == "float") return OSK_SCR_T_FLOAT;
    if (l == "bool") return OSK_SCR_T_BOOL;
    if (l == "string") return OSK_SCR_T_STRING;
    if (l.empty() || l == "none") return OSK_SCR_T_NONE;
    return OSK_SCR_T_OBJECT;
}

bool Compiler::compile(std::string *err) {
    // 1. classes
    for (auto &f : files_) {
        for (auto &o : f->objects) {
            auto c = std::make_unique<ClassInfo>();
            c->name = f->str(o.name);
            c->lname = pex::lower(c->name);
            c->file = f.get();
            c->obj = &o;
            c->parent_lname = pex::lower(f->str(o.parent));
            if (by_name_.count(c->lname)) continue;  // first wins (Update.bsa already overrides in BsaSet)
            by_name_[c->lname] = c.get();
            owned_.push_back(std::move(c));
        }
    }
    // stable order: by lowercase name
    for (auto &c : owned_) order_.push_back(c.get());
    std::sort(order_.begin(), order_.end(), [](ClassInfo *a, ClassInfo *b) { return a->lname < b->lname; });
    for (auto *c : order_) c->name_id = names_.intern(c->lname);
    for (auto *c : order_) {
        if (!c->parent_lname.empty()) {
            c->parent = find_class(c->parent_lname);
            c->parent_id = names_.intern(c->parent_lname);
            if (!c->parent) stats_.missing_parent++;
        }
        if (is_fragment_name(c->lname)) c->flags |= OSK_SCR_CF_FRAGMENT;
    }
    for (auto *c : order_) compute_var_base(*c, 0);
    // 2. natives
    std::vector<NativeInfo> nat;
    for (auto *c : order_) {
        for (auto &s : c->obj->states)
            for (auto &nf : s.functions) {
                if (!nf.fn.is_native()) continue;
                NativeInfo n;
                n.class_name = c->name_id;
                n.func_name = names_.intern(c->file->str(nf.name));
                n.flags = (u16)((nf.fn.is_global() ? OSK_SCR_FF_GLOBAL : 0) | OSK_SCR_FF_NATIVE);
                n.params = (u8)std::min<size_t>(255, nf.fn.params.size());
                std::string rt = pex::lower(c->file->str(nf.fn.return_type));
                n.ret = (rt.size() > 2 && rt.compare(rt.size() - 2, 2, "[]") == 0) ? (u8)OSK_SCR_T_ARRAY : basic_type(rt);
                n.label = c->name + "." + c->file->str(nf.name);
                nat.push_back(n);
                c->flags |= OSK_SCR_CF_NATIVE_BASE;
                stats_.native_decls++;
            }
    }
    std::sort(nat.begin(), nat.end(), [](const NativeInfo &a, const NativeInfo &b) {
        return a.class_name != b.class_name ? a.class_name < b.class_name : a.func_name < b.func_name;
    });
    for (auto &n : nat) {
        if (native_ids_.count({n.class_name, n.func_name})) continue;
        native_ids_[{n.class_name, n.func_name}] = (u32)natives_.size();
        natives_.push_back(n);
    }
    // builtin names always present
    for (const char *b : {"onbeginstate", "onendstate", "oninit", "onupdate", "onactivate", "onload", "oncellload",
                          "ontriggerenter", "ontriggerleave", "gotostate", "getstate", "onupdategametime"})
        names_.intern(b);
    // 2.5. track methods overridden in non-default states or subclasses so OP_CALLMETHOD is never wrongly devirtualized
    overridden_methods_.clear();
    for (const ClassInfo *c : order_) {
        for (const auto &s : c->obj->states) {
            bool is_default = (s.name == 0 || c->file->str(s.name).empty());
            for (const auto &nf : s.functions) {
                if (nf.fn.is_global()) continue;
                u32 fname = names_.intern(c->file->str(nf.name));
                if (!is_default) overridden_methods_.insert(((u64)c->name_id << 32) | fname);
                int depth = 0;
                for (const ClassInfo *anc = c->parent; anc && depth < 64; anc = anc->parent, depth++)
                    overridden_methods_.insert(((u64)anc->name_id << 32) | fname);
            }
        }
    }
    // 3. classes
    for (auto *c : order_) {
        stats_.classes++;
        if (!compile_class(*c)) {
            stats_.failed++;
            if (err && err->empty()) *err = c->name + ": " + c->error;
        }
    }
    return stats_.failed == 0;
}

int Compiler::resolve_method(const ClassInfo *c, u32 name_id, bool want_global) const {
    if (!want_global && c && overridden_methods_.count(((u64)c->name_id << 32) | name_id))
        return -1;  // overridden in a non-default state or subclass: must dispatch dynamically
    for (int depth = 0; c && depth < 64; c = c->parent, depth++) {
        for (auto &s : c->obj->states) {
            if (s.name != 0 && !c->file->str(s.name).empty()) continue;  // default state only
            for (auto &nf : s.functions) {
                if (names_.find(c->file->str(nf.name)) != name_id) continue;
                if (nf.fn.is_native()) {
                    auto it = native_ids_.find({c->name_id, name_id});
                    return it == native_ids_.end() ? -1 : (int)it->second;
                }
                return -1;
            }
        }
        if (want_global) break;  // global functions are not inherited
    }
    return -2;
}

namespace {

struct TypeTable {
    std::vector<OskScrTypeRef> types;
    std::map<std::tuple<u8, u8, u32>, u32> idx;
    u32 get(u8 t, u8 e, u32 cls) {
        auto k = std::make_tuple(t, e, cls);
        auto it = idx.find(k);
        if (it != idx.end()) return it->second;
        OskScrTypeRef r{};
        r.type = t;
        r.elem = e;
        r.class_name = cls;
        u32 i = (u32)types.size();
        types.push_back(r);
        idx[k] = i;
        return i;
    }
};

struct Fail : std::runtime_error {
    using std::runtime_error::runtime_error;
};

}  // namespace

bool Compiler::compile_class(ClassInfo &c) {
    const pex::File &f = *c.file;
    const pex::Object &o = *c.obj;
    TypeTable types;
    std::vector<OskScrValue> consts;
    std::map<std::pair<u8, u32>, u32> const_idx;
    std::vector<std::string> lits;
    std::unordered_map<std::string, u32> lit_idx;
    std::vector<u32> code;
    std::vector<u32> reg_type_words;  // all functions' reg types, concatenated

    auto type_of = [&](const std::string &tn) -> u32 {
        std::string l = pex::lower(tn);
        if (l.size() > 2 && l.compare(l.size() - 2, 2, "[]") == 0) {
            std::string e = l.substr(0, l.size() - 2);
            u8 et = basic_type(e);
            return types.get(OSK_SCR_T_ARRAY, et, et == OSK_SCR_T_OBJECT ? names_.intern(e) : 0);
        }
        u8 t = basic_type(l);
        return types.get(t, 0, t == OSK_SCR_T_OBJECT ? names_.intern(l) : 0);
    };
    auto add_const = [&](u8 type, u32 bits) -> u32 {
        auto k = std::make_pair(type, bits);
        auto it = const_idx.find(k);
        if (it != const_idx.end()) return it->second;
        OskScrValue v{};
        v.type = type;
        v.v.u = bits;
        u32 i = (u32)consts.size();
        consts.push_back(v);
        const_idx[k] = i;
        return i;
    };
    auto add_lit = [&](const std::string &s) -> u32 {
        auto it = lit_idx.find(s);
        if (it != lit_idx.end()) return it->second;
        u32 i = (u32)lits.size();
        lits.push_back(s);
        lit_idx[s] = i;
        return i;
    };
    auto init_value = [&](const pex::Value &v, u8 decl) -> OskScrValue {
        OskScrValue r{};
        switch (v.type) {
        case pex::V_INT: r.type = OSK_SCR_T_INT; r.v.i = v.i; break;
        case pex::V_FLOAT: r.type = OSK_SCR_T_FLOAT; r.v.f = v.f; break;
        case pex::V_BOOL: r.type = OSK_SCR_T_BOOL; r.v.i = v.i; break;
        case pex::V_STRING: r.type = OSK_SCR_T_STRING; r.v.u = add_lit(f.str(v.str)); break;
        default: r.type = OSK_SCR_T_NONE; break;
        }
        // "int x = none" in pex means the type default.
        if (r.type == OSK_SCR_T_NONE && decl != OSK_SCR_T_OBJECT && decl != OSK_SCR_T_ARRAY && decl != OSK_SCR_T_NONE) {
            r.type = decl;
            r.v.u = 0;
            if (decl == OSK_SCR_T_STRING) r.v.u = add_lit("");
        }
        // int literal assigned to a float variable
        if (decl == OSK_SCR_T_FLOAT && r.type == OSK_SCR_T_INT) { r.type = OSK_SCR_T_FLOAT; r.v.f = (f32)v.i; }
        return r;
    };

    // variables
    std::unordered_map<std::string, std::pair<u32, u32>> vars;  // lname -> (slot, type idx)
    std::vector<OskScrVar> var_tab;
    // Ancestors' variables are visible too: the compiler emits direct access to a parent's auto-property
    // backing variable (e.g. defaultAddItemArmorScript writes ::parentUnique_var of defaultAddItemScript).
    // Own variables are inserted last and win.
    {
        std::vector<const ClassInfo *> chain;
        for (const ClassInfo *a = c.parent; a && chain.size() < 64; a = a->parent) chain.push_back(a);
        for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
            const ClassInfo *a = *it;
            for (size_t i = 0; i < a->obj->vars.size(); i++)
                vars[pex::lower(a->file->str(a->obj->vars[i].name))] = {(u32)(a->var_base + i),
                                                                        type_of(a->file->str(a->obj->vars[i].type))};
        }
    }
    for (size_t i = 0; i < o.vars.size(); i++) {
        auto &v = o.vars[i];
        OskScrVar ov{};
        ov.name = names_.intern(f.str(v.name));
        ov.type = type_of(f.str(v.type));
        ov.init = init_value(v.init, types.types[ov.type].type);
        var_tab.push_back(ov);
        vars[pex::lower(f.str(v.name))] = {(u32)(c.var_base + i), ov.type};
    }
    if (c.var_base + o.vars.size() > 0xFFFF) { c.error = "too many variables"; c.failed = true; return false; }

    struct FnJob {
        u32 name;
        u16 flags;
        const pex::Function *fn;
    };
    std::vector<FnJob> jobs;
    std::vector<OskScrProp> props;
    for (auto &p : o.props) {
        OskScrProp op{};
        op.name = names_.intern(f.str(p.name));
        op.type = type_of(f.str(p.type));
        op.flags = p.flags;
        op.var_slot = 0xFFFF;
        op.getter = op.setter = OSK_SCR_NONE;
        if (p.is_auto()) {
            auto it = vars.find(pex::lower(f.str(p.auto_var)));
            if (it != vars.end()) op.var_slot = (u16)it->second.first;
        } else {
            if (p.has_get) { op.getter = (u32)jobs.size(); jobs.push_back({op.name, OSK_SCR_FF_GETTER, &p.get}); }
            if (p.has_set) { op.setter = (u32)jobs.size(); jobs.push_back({op.name, OSK_SCR_FF_SETTER, &p.set}); }
        }
        props.push_back(op);
    }
    std::sort(props.begin(), props.end(), [](const OskScrProp &a, const OskScrProp &b) { return a.name < b.name; });

    struct StateBuild {
        u32 name;
        std::vector<OskScrMethod> methods;
    };
    std::vector<StateBuild> states;
    for (auto &s : o.states) {
        StateBuild sb;
        sb.name = names_.intern(f.str(s.name));
        for (auto &nf : s.functions) {
            OskScrMethod m{names_.intern(f.str(nf.name)), (u32)jobs.size()};
            u16 fl = (u16)((nf.fn.is_global() ? OSK_SCR_FF_GLOBAL : 0) | (nf.fn.is_native() ? OSK_SCR_FF_NATIVE : 0));
            jobs.push_back({m.name, fl, &nf.fn});
            sb.methods.push_back(m);
        }
        std::sort(sb.methods.begin(), sb.methods.end(),
                  [](const OskScrMethod &a, const OskScrMethod &b) { return a.name < b.name; });
        states.push_back(std::move(sb));
    }
    std::sort(states.begin(), states.end(), [](const StateBuild &a, const StateBuild &b) { return a.name < b.name; });

    std::vector<OskScrFunc> funcs;
    try {
        for (auto &job : jobs) {
            const pex::Function &fn = *job.fn;
            OskScrFunc of{};
            of.name = job.name;
            of.flags = job.flags;
            of.param_count = (u16)fn.params.size();
            of.reg_count = (u16)(fn.params.size() + fn.locals.size());
            of.ret_type = (u16)type_of(f.str(fn.return_type));
            of.native_id = OSK_SCR_NONE;
            of.reg_type_off = (u32)reg_type_words.size();  // fixed up to a byte offset later
            std::unordered_map<std::string, u32> regs;
            std::vector<u32> reg_types;
            for (auto &p : fn.params) { regs[pex::lower(f.str(p.name))] = (u32)reg_types.size(); reg_types.push_back(type_of(f.str(p.type))); }
            for (auto &l : fn.locals) {
                std::string ln = pex::lower(f.str(l.name));
                if (!regs.count(ln)) regs[ln] = (u32)reg_types.size();
                reg_types.push_back(type_of(f.str(l.type)));
            }
            reg_type_words.insert(reg_type_words.end(), reg_types.begin(), reg_types.end());
            if (fn.is_native()) {
                auto it = native_ids_.find({c.name_id, job.name});
                if (it != native_ids_.end()) of.native_id = it->second;
                of.code_start = (u32)code.size();
                funcs.push_back(of);
                continue;
            }
            stats_.functions++;
            const u32 self_type = types.get(OSK_SCR_T_OBJECT, 0, c.name_id);
            const u32 none_type = types.get(OSK_SCR_T_NONE, 0, 0);
            // operand resolution; *ty receives the static type index (or none_type)
            auto operand = [&](const pex::Value &v, u32 *ty) -> u32 {
                if (ty) *ty = none_type;
                switch (v.type) {
                case pex::V_NONE: return OSK_SCR_OPERAND(OSK_SCR_OPK_NONE, 0);
                case pex::V_INT:
                    if (ty) *ty = types.get(OSK_SCR_T_INT, 0, 0);
                    if (v.i >= -(1 << 27) && v.i < (1 << 27)) return OSK_SCR_OPERAND(OSK_SCR_OPK_IMM, (u32)v.i);
                    return OSK_SCR_OPERAND(OSK_SCR_OPK_CONST, add_const(OSK_SCR_T_INT, (u32)v.i));
                case pex::V_FLOAT: {
                    if (ty) *ty = types.get(OSK_SCR_T_FLOAT, 0, 0);
                    u32 bits;
                    std::memcpy(&bits, &v.f, 4);
                    return OSK_SCR_OPERAND(OSK_SCR_OPK_CONST, add_const(OSK_SCR_T_FLOAT, bits));
                }
                case pex::V_BOOL:
                    if (ty) *ty = types.get(OSK_SCR_T_BOOL, 0, 0);
                    return OSK_SCR_OPERAND(OSK_SCR_OPK_BOOL, v.i ? 1 : 0);
                case pex::V_STRING:
                    if (ty) *ty = types.get(OSK_SCR_T_STRING, 0, 0);
                    return OSK_SCR_OPERAND(OSK_SCR_OPK_STR, add_lit(f.str(v.str)));
                case pex::V_IDENT: {
                    std::string id = pex::lower(f.str(v.str));
                    auto r = regs.find(id);
                    if (r != regs.end()) {
                        if (ty) *ty = reg_types[r->second];
                        return OSK_SCR_OPERAND(OSK_SCR_OPK_REG, r->second);
                    }
                    auto vv = vars.find(id);
                    if (vv != vars.end()) {
                        if (ty) *ty = vv->second.second;
                        return OSK_SCR_OPERAND(OSK_SCR_OPK_VAR, vv->second.first);
                    }
                    if (id == "self") { if (ty) *ty = self_type; return OSK_SCR_OPERAND(OSK_SCR_OPK_SELF, 0); }
                    if (id == "::nonevar") return OSK_SCR_OPERAND(OSK_SCR_OPK_NONE, 0);
                    if (id == "::state") {
                        if (ty) *ty = types.get(OSK_SCR_T_STRING, 0, 0);
                        return OSK_SCR_OPERAND(OSK_SCR_OPK_STATE, 0);
                    }
                    throw Fail("unknown identifier '" + f.str(v.str) + "'");
                }
                }
                throw Fail("bad value");
            };
            auto name_op = [&](const pex::Value &v) -> u32 {
                if (v.type != pex::V_IDENT && v.type != pex::V_STRING) throw Fail("expected identifier");
                return OSK_SCR_OPERAND(OSK_SCR_OPK_NAME, names_.intern(f.str(v.str)));
            };
            // pass 1: decide final opcode + word offsets
            const size_t n = fn.code.size();
            std::vector<u8> fop(n);
            std::vector<int> native(n, -1);
            std::vector<u32> start(n + 1);
            u32 w = 0;
            for (size_t i = 0; i < n; i++) {
                auto &in = fn.code[i];
                fop[i] = in.op;
                u32 argc = (u32)(in.args.size() + in.varargs.size());
                if (in.op == pex::OP_CALLMETHOD) {
                    u32 rty;
                    operand(in.args[1], &rty);
                    const OskScrTypeRef &tr = types.types[rty];
                    ClassInfo *rc = tr.type == OSK_SCR_T_OBJECT ? find_class(names_.names[tr.class_name]) : nullptr;
                    u32 fname = names_.intern(f.str(in.args[0].str));
                    int r = rc ? resolve_method(rc, fname, false) : -2;
                    if (!rc) stats_.unknown_receiver_type++;
                    if (r >= 0) { fop[i] = OSK_SCR_OP_CALLNATIVE; native[i] = r; }
                    else {
                        if (r == -2) stats_.unresolved_dynamic++;
                        stats_.dynamic_names[names_.names[fname]]++;
                    }
                } else if (in.op == pex::OP_CALLPARENT) {
                    u32 fname = names_.intern(f.str(in.args[0].str));
                    int r = c.parent ? resolve_method(c.parent, fname, false) : -2;
                    if (r >= 0) { fop[i] = OSK_SCR_OP_CALLNATIVE; native[i] = r; argc++; }
                } else if (in.op == pex::OP_CALLSTATIC) {
                    ClassInfo *sc = find_class(pex::lower(f.str(in.args[0].str)));
                    u32 fname = names_.intern(f.str(in.args[1].str));
                    int r = sc ? resolve_method(sc, fname, true) : -2;
                    if (r >= 0) { fop[i] = OSK_SCR_OP_CALLNATIVE; native[i] = r; }
                }
                if (argc > 255) throw Fail("too many call arguments");
                start[i] = w;
                w += 1 + argc;
            }
            start[n] = w;
            of.code_start = (u32)code.size();
            u32 max_args = 0;
            // pass 2: emit
            for (size_t i = 0; i < n; i++) {
                auto &in = fn.code[i];
                stats_.instructions++;
                stats_.opcode_counts[fop[i]]++;
                std::vector<u32> ops;
                u32 aux = 0;
                auto jump = [&](const pex::Value &v) -> u32 {
                    if (v.type != pex::V_INT) throw Fail("bad jump");
                    long t = (long)i + v.i;
                    if (t < 0 || t > (long)n) throw Fail("jump out of range");
                    return OSK_SCR_OPERAND(OSK_SCR_OPK_IMM, start[t]);
                };
                switch (in.op) {
                case pex::OP_JMP: ops.push_back(jump(in.args[0])); break;
                case pex::OP_JMPT:
                case pex::OP_JMPF:
                    ops.push_back(operand(in.args[0], nullptr));
                    ops.push_back(jump(in.args[1]));
                    break;
                case pex::OP_CAST:
                case pex::OP_ARRAY_CREATE: {
                    u32 dty;
                    ops.push_back(operand(in.args[0], &dty));
                    ops.push_back(operand(in.args[1], nullptr));
                    aux = dty;
                    break;
                }
                case pex::OP_CALLMETHOD: {
                    u32 rty;
                    u32 self = operand(in.args[1], &rty);
                    if (fop[i] == OSK_SCR_OP_CALLNATIVE) {
                        ops.push_back(OSK_SCR_OPERAND(OSK_SCR_OPK_IMM, native[i]));
                        natives_[native[i]].refs++;
                        stats_.calls_native++;
                    } else {
                        ops.push_back(name_op(in.args[0]));
                        stats_.calls_dynamic++;
                    }
                    ops.push_back(self);
                    ops.push_back(operand(in.args[2], nullptr));
                    aux = rty;
                    break;
                }
                case pex::OP_CALLPARENT:
                    if (fop[i] == OSK_SCR_OP_CALLNATIVE) {
                        ops.push_back(OSK_SCR_OPERAND(OSK_SCR_OPK_IMM, native[i]));
                        ops.push_back(OSK_SCR_OPERAND(OSK_SCR_OPK_SELF, 0));
                        natives_[native[i]].refs++;
                        stats_.calls_native++;
                    } else {
                        ops.push_back(name_op(in.args[0]));
                        stats_.calls_parent++;
                    }
                    ops.push_back(operand(in.args[1], nullptr));
                    break;
                case pex::OP_CALLSTATIC:
                    if (fop[i] == OSK_SCR_OP_CALLNATIVE) {
                        ops.push_back(OSK_SCR_OPERAND(OSK_SCR_OPK_IMM, native[i]));
                        ops.push_back(OSK_SCR_OPERAND(OSK_SCR_OPK_NONE, 0));
                        natives_[native[i]].refs++;
                        stats_.calls_native++;
                    } else {
                        ops.push_back(name_op(in.args[0]));
                        ops.push_back(name_op(in.args[1]));
                        stats_.calls_static_script++;
                    }
                    ops.push_back(operand(in.args[2], nullptr));
                    break;
                case pex::OP_PROPGET:
                case pex::OP_PROPSET: {
                    u32 rty;
                    ops.push_back(name_op(in.args[0]));
                    ops.push_back(operand(in.args[1], &rty));
                    ops.push_back(operand(in.args[2], nullptr));
                    aux = rty;
                    (in.op == pex::OP_PROPGET ? stats_.propget : stats_.propset)++;
                    break;
                }
                default:
                    for (auto &a : in.args) ops.push_back(operand(a, nullptr));
                    break;
                }
                for (auto &a : in.varargs) ops.push_back(operand(a, nullptr));
                if (pex::op_has_varargs(in.op)) max_args = std::max<u32>(max_args, (u32)in.varargs.size());
                if (aux > 0xFFFF) throw Fail("type table overflow");
                if (code.size() - of.code_start != start[i]) throw Fail("internal: word offset mismatch");
                code.push_back(OSK_SCR_INSN(fop[i], ops.size(), aux));
                code.insert(code.end(), ops.begin(), ops.end());
            }
            of.code_words = (u32)(code.size() - of.code_start);
            of.max_args = max_args;
            funcs.push_back(of);
        }
    } catch (const std::exception &e) {
        c.error = e.what();
        c.failed = true;
        return false;
    }
    stats_.code_words += code.size();

    // serialise
    Blob b;
    OskScrClassHeader h{};
    b.put(h);
    h.magic = OSK_SCR_MAGIC_CLASS;
    h.version = OSK_SCR_VERSION;
    h.name = c.name_id;
    h.parent = c.parent_id;
    h.auto_state = names_.intern(f.str(o.auto_state));
    h.flags = c.flags;
    h.var_base = (u16)c.var_base;
    h.var_count = (u16)var_tab.size();
    h.var_off = b.put_vec(var_tab);
    h.prop_count = (u32)props.size();
    h.prop_off = b.put_vec(props);
    std::vector<OskScrState> st(states.size());
    b.align();
    h.state_count = (u32)st.size();
    h.state_off = b.put_vec(st);
    for (size_t i = 0; i < states.size(); i++) {
        u32 mo = b.put_vec(states[i].methods);
        OskScrState *s = b.at<OskScrState>(h.state_off + (u32)(i * sizeof(OskScrState)));
        s->name = states[i].name;
        s->method_count = (u32)states[i].methods.size();
        s->method_off = mo;
    }
    u32 rt_off = b.put_vec(reg_type_words);
    for (auto &fn : funcs) fn.reg_type_off = rt_off + fn.reg_type_off * 4;
    h.func_count = (u32)funcs.size();
    h.func_off = b.put_vec(funcs);
    h.const_count = (u32)consts.size();
    h.const_off = b.put_vec(consts);
    h.type_count = (u32)types.types.size();
    h.type_off = b.put_vec(types.types);
    h.code_words = (u32)code.size();
    h.code_off = b.put_vec(code);
    std::vector<u32> lit_offs(lits.size());
    h.str_count = (u32)lits.size();
    h.str_off = b.put_vec(lit_offs);
    for (size_t i = 0; i < lits.size(); i++) {
        u32 so = b.put_str(lits[i]);
        *b.at<u32>(h.str_off + (u32)(i * 4)) = so;
    }
    b.align();
    h.size = b.size();
    std::memcpy(b.b.data(), &h, sizeof h);
    c.payload = std::move(b.b);
    return true;
}

std::vector<u8> Compiler::index_payload() const {
    Blob b;
    OskScrIndexHeader h{};
    b.put(h);
    h.magic = OSK_SCR_MAGIC_INDEX;
    h.version = OSK_SCR_VERSION;
    h.name_count = (u32)names_.names.size();
    std::vector<u32> offs(names_.names.size());
    h.name_off_off = b.put_vec(offs);
    std::vector<OskScrNameHash> hashes(names_.names.size());
    for (u32 i = 0; i < names_.names.size(); i++)
        hashes[i] = {osk_scr_name_hash(names_.names[i].data(), (u32)names_.names[i].size()), i};
    std::sort(hashes.begin(), hashes.end(), [](const OskScrNameHash &a, const OskScrNameHash &b) {
        return a.hash != b.hash ? a.hash < b.hash : a.id < b.id;
    });
    h.name_hash_off = b.put_vec(hashes);
    std::vector<OskScrClassDir> dir;
    for (auto *c : order_) {
        if (c->failed) continue;
        OskScrClassDir d{};
        d.name = c->name_id;
        d.parent = c->parent_id;
        d.size = (u32)c->payload.size();
        d.flags = c->flags;
        d.key = osk_scr_class_key(c->name_id);
        dir.push_back(d);
    }
    std::sort(dir.begin(), dir.end(), [](const OskScrClassDir &a, const OskScrClassDir &b) { return a.name < b.name; });
    h.class_count = (u32)dir.size();
    h.class_off = b.put_vec(dir);
    std::vector<OskScrNative> nat;
    for (auto &n : natives_) {
        OskScrNative o{};
        o.class_name = n.class_name;
        o.func_name = n.func_name;
        o.flags = n.flags;
        o.param_count = n.params;
        o.ret_type = n.ret;
        o.ref_count = n.refs;
        nat.push_back(o);
    }
    h.native_count = (u32)nat.size();
    h.native_off = b.put_vec(nat);
    const char *bn[OSK_SCR_BN_COUNT] = {"onbeginstate", "onendstate", "oninit", "onupdate", "onactivate", "onload",
                                        "oncellload", "ontriggerenter", "ontriggerleave", "gotostate", "getstate",
                                        "onupdategametime"};
    for (int i = 0; i < OSK_SCR_BN_COUNT; i++) {
        u32 id = names_.find(bn[i]);
        h.builtin_names[i] = id == OSK_SCR_NONE ? 0 : id;
    }
    for (u32 i = 0; i < names_.names.size(); i++) {
        u32 so = b.put_str(names_.names[i]);
        *b.at<u32>(h.name_off_off + i * 4) = so;
    }
    b.align();
    h.size = b.size();
    std::memcpy(b.b.data(), &h, sizeof h);
    return b.b;
}

}  // namespace script
