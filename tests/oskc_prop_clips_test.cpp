// 'PCLP' / 'PCLS' of doors.osk: what the sequences of a model's NiControllerManager do to its nodes (synthetic NIF).
#include "nif_builder.h"
#include "prop_clips.h"

#include <cmath>
#include <cstdio>
#include <cstring>

using namespace oska;

static int g_fail = 0;
#define CHECK(c)                                                             \
    do {                                                                     \
        if (!(c)) {                                                          \
            std::fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); \
            g_fail++;                                                        \
        }                                                                    \
    } while (0)
#define NEAR(a, b, e) CHECK(std::fabs((double)(a) - (double)(b)) <= (e))

// Root > Lever (10,0,0) > Tip (0,0,5), Root > Glow. "Forward", 1 s .. 3 s: Lever rises 40 and turns 90 degrees about z, and
// Glow disappears in the middle. "Idle" loops and moves nothing.
static std::vector<u8> make_nif() {
    NifBuilder nb;
    const f32 o[3] = {0, 0, 0}, at[3] = {10, 0, 0}, up[3] = {0, 0, 5};
    auto node = [&](const char *name, const f32 t[3], std::vector<s32> children, std::vector<s32> extra = {}) {
        W w;
        nb.av(w, name, t, 1, 0x0E, extra);
        w.u32_((u32)children.size());
        for (s32 c : children) w.s32_(c);
        w.u32_(0);
        return nb.add("NiNode", w);
    };
    W td;
    const f32 h = std::sqrt(0.5f);
    td.u32_(2); td.u32_(1);
    for (f32 v : {1.f, 1.f, 0.f, 0.f, 0.f}) td.f(v);
    for (f32 v : {3.f, h, 0.f, 0.f, h}) td.f(v);
    td.u32_(2); td.u32_(1);
    for (f32 v : {1.f, 10.f, 0.f, 0.f}) td.f(v);
    for (f32 v : {3.f, 10.f, 0.f, 40.f}) td.f(v);
    td.u32_(0);
    const s32 data = nb.add("NiTransformData", td);
    W ti;
    for (int i = 0; i < 8; i++) ti.f(-3.4028235e38f);
    ti.s32_(data);
    const s32 move = nb.add("NiTransformInterpolator", ti);
    W bd;
    bd.u32_(2); bd.u32_(1);
    bd.f(1); bd.u8_(1);
    bd.f(2); bd.u8_(0);
    const s32 bdata = nb.add("NiBoolData", bd);
    W bi;
    bi.u8_(2); bi.s32_(bdata);
    const s32 vis = nb.add("NiBoolInterpolator", bi);
    W tk;
    tk.u32_(nb.sidx("")); tk.u32_(2);
    tk.f(1); tk.u32_(nb.sidx("start"));
    tk.f(3); tk.u32_(nb.sidx("end"));
    const s32 text = nb.add("NiTextKeyExtraData", tk);
    auto sequence = [&](const char *name, std::vector<std::array<s32, 1>> ip, std::vector<std::pair<const char *, const char *>> who,
                        u32 cycle, f32 from, f32 to, s32 keys) {
        W s;
        s.u32_(nb.sidx(name)); s.u32_((u32)ip.size()); s.u32_(1);
        for (size_t i = 0; i < ip.size(); i++) {
            s.s32_(ip[i][0]); s.s32_(-1); s.u8_(0);
            s.u32_(nb.sidx(who[i].first)); s.u32_(nb.sidx("")); s.u32_(nb.sidx(who[i].second)); s.u32_(nb.sidx("")); s.u32_(nb.sidx(""));
        }
        s.f(1); s.s32_(keys); s.u32_(cycle); s.f(1); s.f(from); s.f(to); s.s32_(-1); s.u32_(nb.sidx("Root")); s.u16_(0);
        nb.add("NiControllerSequence", s);
    };
    sequence("Forward", {{move}, {vis}}, {{"Lever", "NiTransformController"}, {"Glow", "NiVisController"}}, 2, 1, 3, text);
    sequence("Idle", {}, {}, 0, 0, 4, -1);
    W bg;
    bg.u32_(nb.sidx("BGED")); bg.u32_(nb.sidx("Lever01\\Lever01.hkx")); bg.u8_(0);
    const s32 graph = nb.add("BSBehaviorGraphExtraData", bg);
    const s32 tip = node("Tip", up, {}), lever = node("Lever", at, {tip}), glow = node("Glow", o, {});
    return nb.finish(node("Root", o, {lever, glow}, {graph}));
}

int main() {
    const std::vector<u8> nif = make_nif();
    PropModel m;
    std::string err;
    CHECK(read_prop_model(nif, m, err));
    if (!err.empty()) std::fprintf(stderr, "%s\n", err.c_str());
    CHECK(m.behavior == "meshes/lever01/lever01.hkx" && m.clips.size() == 2);
    if (m.clips.size() != 2) return 1;

    PropClipTables t;
    t.add(0x900, "meshes/lever.nif", m);
    t.add(0x100, "meshes/lever.nif", m); // the same file: shares the lists
    t.add(0x500, "meshes/rock.nif", PropModel()); // nothing to say about it
    CHECK(t.models() == 2);
    const std::vector<u8> a = t.clips(), s = t.strings();
    const auto *h = (const OskRecTableHeader *)a.data(), *sh = (const OskRecTableHeader *)s.data();
    CHECK(h->count == 2 && h->row_size == sizeof(OskRecPropModel) && h->lists_offset + h->lists_count * 4 <= a.size());
    auto str = [&](u32 o) { return o < sh->count ? std::string((const char *)s.data() + sh->rows_offset + o) : std::string("?"); };
    const u32 *lists = (const u32 *)(a.data() + h->lists_offset);
    CHECK(osk_rec_find(a.data(), 0x500) == nullptr);
    const auto *r = (const OskRecPropModel *)osk_rec_find(a.data(), 0x900), *r2 = (const OskRecPropModel *)osk_rec_find(a.data(), 0x100);
    CHECK(r && r2 && !std::memcmp(r, r2, sizeof *r));
    if (!r) return 1;
    CHECK(r->flags == OSK_PROPM_BEHAVIOR && str(r->behavior) == "meshes/lever01/lever01.hkx" && r->clip_count == 2);
    const auto *c = (const OskRecPropClip *)(lists + r->clips);
    CHECK(str(c[0].name) == "Forward" && c[0].seconds == 2.f && c[0].cycle == OSK_PROPC_CLAMP && c[0].node_count == 2);
    CHECK(str(c[1].name) == "Idle" && c[1].seconds == 4.f && c[1].cycle == OSK_PROPC_LOOP && !c[1].node_count && !c[1].text_count);
    CHECK(c[0].text_count == 2);
    const auto *x = (const OskRecPropText *)(lists + c[0].texts);
    CHECK(x[0].at == 0.f && str(x[0].text) == "start" && x[1].at == 2.f && str(x[1].text) == "end");
    const auto *n = (const OskRecPropNode *)(lists + c[0].nodes); // by name
    CHECK(str(n[0].name) == "Glow" && (n[0].flags & 0xFFFFu) == (OSK_PROPN_STILL | OSK_PROPN_VISIBILITY | OSK_PROPN_SHOWN_FIRST));
    CHECK(n[0].flags >> OSK_PROPN_WHEN == 32768u); // it goes in the middle
    CHECK(str(n[1].name) == "Lever" && n[1].flags == 0);
    static const f32 id[7] = {0, 0, 0, 0, 0, 0, 1};
    for (int i = 0; i < 7; i++) {
        NEAR(n[1].key[0][i], id[i], 1e-5);
        CHECK(n[0].key[4][i] == id[i]);
    }
    // model space: the place it rests at, (10,0,0), goes to (10,0,40) turned by 90 degrees
    static const f32 last[7] = {10, -10, 40, 0, 0, 0.70710678f, 0.70710678f};
    for (int i = 0; i < 7; i++) NEAR(n[1].key[OSK_PROP_KEYS - 1][i], last[i], 1e-4);
    NEAR(n[1].key[4][2], 20, 1e-4);
    NEAR(n[1].key[4][5], std::sin(M_PI / 8), 1e-4);

    // damaged: refused or read in part, never past the end
    for (size_t k = 0; k < nif.size(); k += 3) {
        PropModel p;
        read_prop_model(std::vector<u8>(nif.begin(), nif.begin() + (long)k), p, err);
    }
    if (g_fail) return 1;
    std::printf("oskc prop clips: ok\n");
    return 0;
}
