// osk-physics fixed_refs (tools/oskc/main_physics.cpp): defaultDisableHavokOnLoad on the reference or on its base
// form, and no havokOnHit / havokOnActivate / havokOnZKey prop baked as fixed. The tool's translation unit is
// included with its main() renamed.
#define main osk_physics_main
#include "../tools/oskc/main_physics.cpp"
#undef main

#include <cstdio>
#include <initializer_list>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { g_fail++; std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

namespace {
struct Vm {
    std::vector<u8> b;
    template <typename T> void put(T v) { const u8 *p = (const u8 *)&v; b.insert(b.end(), p, p + sizeof v); }
    void ws(const std::string &s) { put((u16)s.size()); b.insert(b.end(), s.begin(), s.end()); }
};
// VMAD v5, object format 2, one script per entry with bool props (name, value, status)
std::vector<u8> vmad(std::initializer_list<std::pair<std::string, std::vector<std::tuple<std::string, u8, u8>>>> scripts,
                     bool with_object_prop = false) {
    Vm v;
    v.put((s16)5); v.put((s16)2); v.put((u16)scripts.size());
    for (const auto &sc : scripts) {
        v.ws(sc.first);
        v.put((u8)0);
        v.put((u16)(sc.second.size() + (with_object_prop ? 1 : 0)));
        if (with_object_prop) {  // a leading object property is skipped correctly
            v.ws("linkHavokPartner"); v.put((u8)1); v.put((u8)1);
            v.put((u16)0); v.put((s16)-1); v.put((u32)0x1234);
        }
        for (const auto &p : sc.second) {
            v.ws(std::get<0>(p)); v.put((u8)5); v.put(std::get<2>(p)); v.put(std::get<1>(p));
        }
    }
    return v.b;
}
HavokScript parse(const std::vector<u8> &b) { return vmad_havok_script(b.data(), (u32)b.size()); }
}  // namespace

int main() {
    const HavokScript none;
    // plain script on the reference: fixed
    HavokScript plain = parse(vmad({{"defaultDisableHavokOnLoad", {}}}));
    CHECK(plain.attached && plain.on_hit < 0);
    CHECK(havok_fixed_ref(none, plain));
    // only on the base form: every reference of it is fixed
    CHECK(havok_fixed_ref(plain, none));
    // other scripts only: not fixed
    CHECK(!parse(vmad({{"SomeOtherScript", {{"havokOnHit", 1, 1}}}})).attached);
    CHECK(!havok_fixed_ref(none, parse(vmad({{"SomeOtherScript", {}}}))));
    // havokOnHit / havokOnActivate / havokOnZKey true: wakes up in the game, not baked
    for (const char *p : {"havokOnHit", "HavokOnActivate", "havokOnZKey"}) {
        HavokScript h = parse(vmad({{"DefaultDisableHavokOnLoad", {{p, 1, 1}}}}, true));
        CHECK(h.attached);
        CHECK(!havok_fixed_ref(none, h));
        CHECK(!havok_fixed_ref(h, none));  // set on the base form
    }
    // explicitly false is still fixed; a removed (status 3) property falls back to the default (false)
    CHECK(havok_fixed_ref(none, parse(vmad({{"defaultDisableHavokOnLoad", {{"havokOnHit", 0, 1}}}}))));
    CHECK(havok_fixed_ref(none, parse(vmad({{"defaultDisableHavokOnLoad", {{"havokOnHit", 1, 3}}}}))));
    // the reference overrides its base form's property
    HavokScript base_hit = parse(vmad({{"defaultDisableHavokOnLoad", {{"havokOnHit", 1, 1}}}}));
    HavokScript ref_nohit = parse(vmad({{"defaultDisableHavokOnLoad", {{"havokOnHit", 0, 1}}}}));
    CHECK(!havok_fixed_ref(base_hit, plain));   // ref attaches without setting it: the base's value holds
    CHECK(havok_fixed_ref(base_hit, ref_nohit));
    CHECK(!havok_fixed_ref(plain, base_hit));
    // a truncated VMAD falls back to the name scan
    std::vector<u8> t = vmad({{"defaultDisableHavokOnLoad", {{"havokOnHit", 1, 1}}}});
    t.resize(t.size() - 1);
    HavokScript tr = parse(t);
    CHECK(tr.attached && tr.on_hit < 0);
    if (g_fail) { std::printf("%d failure(s)\n", g_fail); return 1; }
    std::printf("oskc physics vmad tests ok\n");
    return 0;
}
