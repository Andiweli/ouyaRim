// Papyrus .pex reader. See pex.h for the layout. Owner: S.
#include "pex.h"

#include <cstring>
#include <stdexcept>

namespace pex {

namespace {

struct Fail : std::runtime_error {
    using std::runtime_error::runtime_error;
};

class BE {
public:
    BE(const u8 *p, size_t n) : p_(p), n_(n) {}
    size_t pos() const { return pos_; }
    void need(size_t k) const {
        if (k > n_ - pos_) throw Fail("read past end at " + std::to_string(pos_));
    }
    u8 u8_() { need(1); return p_[pos_++]; }
    u16 u16_() { need(2); u16 v = (u16)((p_[pos_] << 8) | p_[pos_ + 1]); pos_ += 2; return v; }
    u32 u32_() {
        need(4);
        u32 v = ((u32)p_[pos_] << 24) | ((u32)p_[pos_ + 1] << 16) | ((u32)p_[pos_ + 2] << 8) | p_[pos_ + 3];
        pos_ += 4;
        return v;
    }
    u64 u64_() { u64 hi = u32_(); return (hi << 32) | u32_(); }
    std::string wstr() {
        u16 n = u16_();
        need(n);
        std::string s((const char *)p_ + pos_, n);
        pos_ += n;
        return s;
    }

private:
    const u8 *p_;
    size_t n_;
    size_t pos_ = 0;
};

struct Parser {
    BE r;
    File &f;
    u16 nstr = 0;

    u16 sref() {
        u16 i = r.u16_();
        if (i >= nstr) throw Fail("string index " + std::to_string(i) + " out of range at " + std::to_string(r.pos()));
        return i;
    }
    Value value() {
        Value v;
        v.type = r.u8_();
        switch (v.type) {
        case V_NONE: break;
        case V_IDENT:
        case V_STRING: v.str = sref(); break;
        case V_INT: v.i = (s32)r.u32_(); break;
        case V_FLOAT: { u32 b = r.u32_(); std::memcpy(&v.f, &b, 4); break; }
        case V_BOOL: v.i = r.u8_(); break;
        default: throw Fail("bad value type " + std::to_string(v.type) + " at " + std::to_string(r.pos()));
        }
        return v;
    }
    void function(Function &fn) {
        fn.return_type = sref();
        fn.doc = sref();
        fn.user_flags = r.u32_();
        fn.flags = r.u8_();
        u16 np = r.u16_();
        fn.params.resize(np);
        for (auto &p : fn.params) { p.name = sref(); p.type = sref(); }
        u16 nl = r.u16_();
        fn.locals.resize(nl);
        for (auto &l : fn.locals) { l.name = sref(); l.type = sref(); }
        u16 ni = r.u16_();
        fn.code.resize(ni);
        for (auto &in : fn.code) {
            in.op = r.u8_();
            if (in.op >= OP_COUNT) throw Fail("bad opcode " + std::to_string(in.op) + " at " + std::to_string(r.pos()));
            int n = op_fixed_args(in.op);
            in.args.resize(n);
            for (auto &a : in.args) a = value();
            if (op_has_varargs(in.op)) {
                Value c = value();
                if (c.type != V_INT || c.i < 0) throw Fail("bad vararg count");
                in.varargs.resize(c.i);
                for (auto &a : in.varargs) a = value();
            }
        }
    }
    void object(Object &o) {
        o.name = sref();
        size_t start = r.pos();
        u32 size = r.u32_();
        o.parent = sref();
        o.doc = sref();
        o.user_flags = r.u32_();
        o.auto_state = sref();
        u16 nv = r.u16_();
        o.vars.resize(nv);
        for (auto &v : o.vars) { v.name = sref(); v.type = sref(); v.user_flags = r.u32_(); v.init = value(); }
        u16 np = r.u16_();
        o.props.resize(np);
        for (auto &p : o.props) {
            p.name = sref();
            p.type = sref();
            p.doc = sref();
            p.user_flags = r.u32_();
            p.flags = r.u8_();
            if (p.flags & 4) {
                p.auto_var = sref();
            } else {
                if (p.flags & 1) { p.has_get = true; function(p.get); }
                if (p.flags & 2) { p.has_set = true; function(p.set); }
            }
        }
        u16 ns = r.u16_();
        o.states.resize(ns);
        for (auto &s : o.states) {
            s.name = sref();
            u16 nf = r.u16_();
            s.functions.resize(nf);
            for (auto &nfn : s.functions) { nfn.name = sref(); function(nfn.fn); }
        }
        if (r.pos() - start != size) throw Fail("object size mismatch (" + std::to_string(r.pos() - start) + " vs " +
                                                std::to_string(size) + ")");
    }
    void run() {
        f.magic = r.u32_();
        if (f.magic != PEX_MAGIC) throw Fail("bad magic");
        f.major = r.u8_();
        f.minor = r.u8_();
        f.game_id = r.u16_();
        if (f.major != 3) throw Fail("unsupported version " + std::to_string(f.major) + "." + std::to_string(f.minor));
        if (f.game_id != 1) throw Fail("not a Skyrim pex (game id " + std::to_string(f.game_id) + ")");
        f.compile_time = r.u64_();
        f.source = r.wstr();
        f.user = r.wstr();
        f.machine = r.wstr();
        nstr = r.u16_();
        f.strings.resize(nstr);
        for (auto &s : f.strings) s = r.wstr();
        f.has_debug = r.u8_() != 0;
        if (f.has_debug) {
            f.debug_time = r.u64_();
            u16 n = r.u16_();
            f.debug.resize(n);
            for (auto &d : f.debug) {
                d.object = sref();
                d.state = sref();
                d.function = sref();
                d.kind = r.u8_();
                u16 k = r.u16_();
                d.lines.resize(k);
                for (auto &l : d.lines) l = r.u16_();
            }
        }
        u16 nuf = r.u16_();
        for (u16 i = 0; i < nuf; i++) {
            u16 nm = sref();
            u8 bit = r.u8_();
            f.user_flag_names.emplace_back(nm, bit);
        }
        u16 no = r.u16_();
        f.objects.resize(no);
        for (auto &o : f.objects) object(o);
    }
};

const signed char kFixed[OP_COUNT] = {
    0, 3, 3, 3, 3, 3, 3, 3, 3, 3,  // nop .. imod
    2, 2, 2, 2, 2,                 // not ineg fneg assign cast
    3, 3, 3, 3, 3,                 // cmp_*
    1, 2, 2,                       // jmp jmpt jmpf
    3, 2, 3,                       // callmethod (name,self,dest) callparent (name,dest) callstatic (obj,name,dest)
    1, 3, 3, 3,                    // return strcat propget propset
    2, 2, 3, 3, 4, 4               // array_create length get set find rfind
};

const char *kNames[OP_COUNT] = {
    "nop", "iadd", "fadd", "isub", "fsub", "imul", "fmul", "idiv", "fdiv", "imod", "not", "ineg", "fneg",
    "assign", "cast", "cmp_eq", "cmp_lt", "cmp_le", "cmp_gt", "cmp_ge", "jmp", "jmpt", "jmpf", "callmethod",
    "callparent", "callstatic", "return", "strcat", "propget", "propset", "array_create", "array_length",
    "array_getelement", "array_setelement", "array_findelement", "array_rfindelement"};

}  // namespace

int op_fixed_args(u8 op) { return op < OP_COUNT ? kFixed[op] : -1; }
bool op_has_varargs(u8 op) { return op == OP_CALLMETHOD || op == OP_CALLPARENT || op == OP_CALLSTATIC; }
const char *op_name(u8 op) { return op < OP_COUNT ? kNames[op] : "?"; }

const std::string &File::str(u16 i) const {
    static const std::string empty;
    return i < strings.size() ? strings[i] : empty;
}

bool parse(const u8 *data, size_t size, File &out, std::string *err) {
    out = File{};
    Parser p{BE(data, size), out};
    try {
        p.run();
    } catch (const std::exception &e) {
        if (err) *err = e.what();
        return false;
    }
    return true;
}

std::string lower(const std::string &s) {
    std::string o = s;
    for (auto &c : o)
        if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
    return o;
}

}  // namespace pex
