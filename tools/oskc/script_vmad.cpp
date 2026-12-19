// ESM VMAD -> bindings payload. Owner: S. See script_vmad.h.
#include "script_vmad.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>

namespace script {

using namespace osk::esm;

namespace {

struct Fail : std::runtime_error {
    using std::runtime_error::runtime_error;
};

struct Prop {
    u32 name;
    OskScrValue v;
    std::vector<OskScrValue> arr;  // for arrays
    std::vector<std::string> arr_str;
    std::string str;
};
struct Attach {
    u32 cls;
    u16 alias;
    bool removed = false; // the reference takes this script of its base's away
    std::vector<Prop> props;
};
struct FormB {
    u32 form;
    u16 kind;
    std::vector<Attach> att;
    std::vector<OskScrBindFrag> frags;
};

struct P {
    const u8 *p;
    size_t n, pos = 0;
    s16 version = 0, objfmt = 1;
    u16 plugin;
    const LoadOrder &lo;
    Compiler &c;
    VmadStats &st;

    void need(size_t k) { if (k > n - pos) throw Fail("VMAD overrun at " + std::to_string(pos)); }
    u8 u8_() { need(1); return p[pos++]; }
    u16 u16_() { need(2); u16 v; std::memcpy(&v, p + pos, 2); pos += 2; return v; }
    u32 u32_() { need(4); u32 v; std::memcpy(&v, p + pos, 4); pos += 4; return v; }
    std::string wstr() { u16 l = u16_(); need(l); std::string s((const char *)p + pos, l); pos += l; return s; }
    OskScrValue object() {
        u32 form;
        s16 alias;
        if (objfmt == 1) { form = u32_(); alias = (s16)u16_(); u16_(); }
        else { u16_(); alias = (s16)u16_(); form = u32_(); }
        OskScrValue v{};
        v.type = OSK_SCR_T_OBJECT;
        v.v.u = form ? lo.resolve(plugin, form) : 0;
        v.aux = (u16)(alias >= 0 ? alias + 1 : 0);
        return v;
    }
    u32 cls_name(const std::string &s) {
        u32 id = c.names().intern(s);
        if (!c.find_class(pex::lower(s))) { st.missing_class_refs++; st.missing_classes[s]++; }
        return id;
    }
    void scripts(std::vector<Attach> &out, u16 alias) {
        u16 ns = u16_();
        for (u16 i = 0; i < ns; i++) {
            Attach a;
            a.cls = cls_name(wstr());
            a.alias = alias;
            a.removed = version >= 4 && (u8_() & 2) != 0; // status: 0 its own, 1 inherited, 3 inherited and removed
            u16 np = u16_();
            for (u16 k = 0; k < np; k++) {
                Prop pr{};
                pr.name = c.names().intern(wstr());
                u8 type = u8_();
                if (version >= 4) u8_();
                pr.v = OskScrValue{};
                auto scalar = [&](u8 t) -> OskScrValue {
                    OskScrValue v{};
                    switch (t) {
                    case 1: return object();
                    case 3: v.type = OSK_SCR_T_INT; v.v.i = (s32)u32_(); break;
                    case 4: v.type = OSK_SCR_T_FLOAT; v.v.u = u32_(); break;
                    case 5: v.type = OSK_SCR_T_BOOL; v.v.i = u8_() ? 1 : 0; break;
                    default: throw Fail("bad property type " + std::to_string(t));
                    }
                    return v;
                };
                if (type == 2) { pr.v.type = OSK_SCR_T_STRING; pr.str = wstr(); }
                else if (type >= 11 && type <= 15) {
                    u32 cnt = u32_();
                    if (cnt > 4096) throw Fail("array too long");
                    static const u8 elem_of[] = {OSK_SCR_T_OBJECT, OSK_SCR_T_STRING, OSK_SCR_T_INT, OSK_SCR_T_FLOAT, OSK_SCR_T_BOOL};
                    pr.v.type = OSK_SCR_T_ARRAY;
                    pr.v.elem = elem_of[type - 11];
                    for (u32 e = 0; e < cnt; e++) {
                        if (type == 12) { pr.arr_str.push_back(wstr()); OskScrValue sv{}; sv.type = OSK_SCR_T_STRING; pr.arr.push_back(sv); }
                        else { pr.arr.push_back(scalar((u8)(type - 10))); pr.arr_str.emplace_back(); }
                    }
                } else pr.v = scalar(type);
                a.props.push_back(std::move(pr));
                st.properties++;
            }
            if (a.removed) {
                st.scripts_removed++;
                if (alias) continue; // an alias inherits nothing: there is no script to keep away
                a.props.clear();
            } else {
                st.scripts_attached++;
                if (alias) st.alias_scripts++;
            }
            out.push_back(std::move(a));
        }
    }
    void frag(std::vector<OskScrBindFrag> &out, u16 kind, u16 index, s32 log) {
        OskScrBindFrag f{};
        f.kind = kind;
        f.index = index;
        f.log = log;
        f.class_name = cls_name(wstr());
        f.func_name = c.names().intern(wstr());
        out.push_back(f);
        st.fragments++;
    }
    void flagged(FormB &fb, u8 flags, int nbits) {
        static const u16 kinds[3] = {OSK_SCR_FK_BEGIN, OSK_SCR_FK_END, OSK_SCR_FK_CHANGE};
        for (int b = 0; b < nbits; b++)
            if (flags & (1 << b)) { u8_(); frag(fb.frags, kinds[b], 0, 0); }
    }
};

u16 kind_of(u32 t) {
    if (t == tag("QUST")) return OSK_SCR_BK_QUST;
    if (t == tag("REFR")) return OSK_SCR_BK_REFR;
    if (t == tag("ACHR")) return OSK_SCR_BK_ACHR;
    if (t == tag("ACTI")) return OSK_SCR_BK_ACTI;
    if (t == tag("NPC_")) return OSK_SCR_BK_NPC_;
    if (t == tag("PACK")) return OSK_SCR_BK_PACK;
    if (t == tag("INFO")) return OSK_SCR_BK_INFO;
    if (t == tag("SCEN")) return OSK_SCR_BK_SCEN;
    if (t == tag("PERK")) return OSK_SCR_BK_PERK;
    return OSK_SCR_BK_OTHER;
}

}  // namespace

std::vector<u8> build_bindings(const LoadOrder &lo, Compiler &c, VmadStats &st) {
    std::vector<FormB> forms;
    const u32 VMAD = tag("VMAD");
    for (const Record &r : lo.records()) {
        if (lo.winner(r.form_id) != &r || r.deleted()) continue;
        RecordData d;
        // cheap pre-filter on uncompressed bodies: walk the subrecord headers looking for VMAD
        if (!r.compressed()) {
            bool has = false;
            u32 pos = 0, big = 0;
            while (pos + 6 <= r.body_size) {
                u32 t;
                u16 sz;
                std::memcpy(&t, r.body + pos, 4);
                std::memcpy(&sz, r.body + pos + 4, 2);
                if (t == VMAD) { has = true; break; }
                u32 len = sz;
                if (t == tag("XXXX") && pos + 10 <= r.body_size) std::memcpy(&big, r.body + pos + 6, 4);
                else if (big) { len = big; big = 0; }
                pos += 6 + len;
            }
            if (!has) continue;
        }
        if (!lo.read(r, d)) continue;
        const Subrecord *s = d.find(VMAD);
        if (!s) continue;
        std::string ty = tag_str(r.type);
        st.records_with_vmad[ty]++;
        FormB fb;
        fb.form = r.form_id;
        fb.kind = kind_of(r.type);
        P p{s->data, s->size, 0, 0, 1, r.plugin, lo, c, st};
        try {
            p.version = (s16)p.u16_();
            p.objfmt = (s16)p.u16_();
            p.scripts(fb.att, 0);
            if (p.pos < p.n) {
                if (r.type == tag("INFO")) {
                    p.u8_();
                    u8 flags = p.u8_();
                    p.wstr();
                    p.flagged(fb, flags, 2);
                } else if (r.type == tag("PACK")) {
                    p.u8_();
                    u8 flags = p.u8_();
                    p.wstr();
                    p.flagged(fb, flags, 3);
                } else if (r.type == tag("PERK")) {
                    p.u8_();
                    p.wstr();
                    u16 n = p.u16_();
                    for (u16 i = 0; i < n; i++) {
                        u16 idx = p.u16_();
                        p.u16_();
                        p.u8_();
                        p.frag(fb.frags, OSK_SCR_FK_PERK, idx, 0);
                    }
                } else if (r.type == tag("QUST")) {
                    p.u8_();
                    u16 nf = p.u16_();
                    p.wstr();
                    for (u16 i = 0; i < nf; i++) {
                        u16 stage = p.u16_();
                        p.u16_();
                        s32 log = (s32)p.u32_();
                        p.u8_();
                        p.frag(fb.frags, OSK_SCR_FK_STAGE, stage, log);
                    }
                    u16 na = p.u16_();
                    for (u16 i = 0; i < na; i++) {
                        OskScrValue ao = p.object();
                        s16 ver = (s16)p.u16_(), fmt = (s16)p.u16_();
                        s16 sv = p.version, sf = p.objfmt;
                        p.version = ver;
                        p.objfmt = fmt;
                        p.scripts(fb.att, ao.aux ? ao.aux : 0xFFFF);
                        p.version = sv;
                        p.objfmt = sf;
                    }
                } else if (r.type == tag("SCEN")) {
                    p.u8_();
                    u8 flags = p.u8_();
                    p.wstr();
                    p.flagged(fb, flags, 2);
                    u16 np = p.u16_();
                    for (u16 i = 0; i < np; i++) {
                        // verified on Skyrim.esm SCEN 0010CED1: u8 flags, u32 phase, u8 ?, wstring, wstring
                        u8 fl = p.u8_();
                        u32 phase = p.u32_();
                        p.u8_();
                        p.frag(fb.frags, (fl & 2) ? OSK_SCR_FK_PHASE_END : OSK_SCR_FK_PHASE_BEGIN, (u16)phase, fl);
                    }
                }
            }
            if (p.pos != p.n) st.trailing_bytes[ty]++;
        } catch (const std::exception &e) {
            st.parse_failures[ty]++;
            if (std::getenv("OSK_VMAD_DUMP") && st.parse_failures[ty] <= 2) {
                std::fprintf(stderr, "%s %08X size %u:", ty.c_str(), r.form_id, s->size);
                for (u32 q = 0; q < s->size; q++) std::fprintf(stderr, "%s%02x", q % 32 ? " " : "\n  ", s->data[q]);
                std::fprintf(stderr, "\n");
            }
            if (st.first_error.empty())
                {
                char hx[16];
                std::snprintf(hx, sizeof hx, "%08X", r.form_id);
                st.first_error = ty + " " + hx + ": " + e.what();
            }
            continue;
        }
        forms.push_back(std::move(fb));
    }
    std::sort(forms.begin(), forms.end(), [](const FormB &a, const FormB &b) { return a.form < b.form; });

    // serialise
    Blob b;
    OskScrBindHeader h{};
    b.put(h);
    h.magic = OSK_SCR_MAGIC_BIND;
    h.version = OSK_SCR_VERSION;
    h.form_count = (u32)forms.size();
    std::vector<OskScrBindForm> ftab(forms.size());
    h.form_off = b.put_vec(ftab);
    for (size_t i = 0; i < forms.size(); i++) {
        FormB &fb = forms[i];
        OskScrBindForm bf{};
        bf.form_id = fb.form;
        bf.kind = fb.kind;
        bf.attach_count = (u16)fb.att.size();
        std::vector<OskScrBindAttach> at(fb.att.size());
        bf.attach_off = b.put_vec(at);
        for (size_t k = 0; k < fb.att.size(); k++) {
            Attach &a = fb.att[k];
            std::vector<OskScrBindProp> props(a.props.size());
            for (size_t q = 0; q < a.props.size(); q++) {
                Prop &pr = a.props[q];
                props[q].name = pr.name;
                props[q].value = pr.v;
                if (pr.v.type == OSK_SCR_T_STRING) {
                    props[q].value.v.u = b.put_str(pr.str);
                } else if (pr.v.type == OSK_SCR_T_ARRAY) {
                    for (size_t e = 0; e < pr.arr.size(); e++)
                        if (pr.arr[e].type == OSK_SCR_T_STRING) pr.arr[e].v.u = b.put_str(pr.arr_str[e]);
                    b.align();
                    OskScrBindArray ah{(u32)pr.arr.size(), pr.v.elem};
                    u32 off = b.put(ah);
                    if (!pr.arr.empty()) b.put(pr.arr.data(), pr.arr.size() * sizeof(OskScrValue));
                    props[q].value.v.u = off;
                }
            }
            u32 po = b.put_vec(props);
            OskScrBindAttach *ap = b.at<OskScrBindAttach>(bf.attach_off + (u32)(k * sizeof(OskScrBindAttach)));
            ap->class_name = a.cls;
            ap->alias = a.removed ? OSK_SCR_ATTACH_REMOVED : a.alias == 0xFFFF ? 0 : a.alias;
            ap->prop_count = (u16)a.props.size();
            ap->prop_off = po;
        }
        bf.frag_count = (u32)fb.frags.size();
        bf.frag_off = b.put_vec(fb.frags);
        *b.at<OskScrBindForm>(h.form_off + (u32)(i * sizeof(OskScrBindForm))) = bf;
    }
    b.align();
    h.size = b.size();
    h.missing_classes = (u32)st.missing_classes.size();
    std::memcpy(b.b.data(), &h, sizeof h);
    return b.b;
}

}  // namespace script
