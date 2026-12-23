/* engine/actor/body_clips.h on a table made here: a dragon's skin that goes, its skeleton's glow, a wound that bleeds and closes. */
extern "C" {
#include "actor/body_clips.h"
}

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); g_fail = 1; } } while (0)
#define CHECK_NEAR(a, b, e) CHECK(std::fabs((a) - (b)) < (e))

namespace {
u32 n(const char *s) { return osk_bodyfx_name(s); }
struct Table {
    std::vector<OskBodyFxModel> m;
    std::vector<OskBodyFxClip> c;
    std::vector<OskBodyFxTrack> t;
    std::vector<f32> k;
    std::vector<u64> out;
    void track(u8 target, u8 part, std::vector<f32> keys) {
        t.push_back({target, part, (u16)(keys.size() / 4), (u32)(k.size() / 4)});
        k.insert(k.end(), keys.begin(), keys.end());
        c.back().track_count++;
    }
    void clip(const char *name, const char *after, f32 stop) {
        c.push_back({n(name), after ? n(after) : 0u, (u32)t.size(), 0, stop, 0});
        m.back().clip_count++;
    }
    void model(u64 key, u32 node) { m.push_back({key, node, (u32)c.size(), 0, 0}); }
    u32 write() {
        OskBodyFxHeader h{};
        h.magic = OSK_BODYFX_MAGIC, h.version = OSK_BODYFX_VERSION;
        std::vector<u8> b(sizeof h);
        auto add = [&](const void *p, size_t size) {
            while (b.size() & 7) b.push_back(0);
            const u32 at = (u32)b.size();
            b.insert(b.end(), (const u8 *)p, (const u8 *)p + size);
            return at;
        };
        h.model_count = (u32)m.size(), h.model_offset = add(m.data(), m.size() * sizeof m[0]);
        h.clip_count = (u32)c.size(), h.clip_offset = add(c.data(), c.size() * sizeof c[0]);
        h.track_count = (u32)t.size(), h.track_offset = add(t.data(), t.size() * sizeof t[0]);
        h.key_count = (u32)k.size() / 4, h.key_offset = add(k.data(), k.size() * 4);
        std::memcpy(b.data(), &h, sizeof h);
        out.assign((b.size() + 7) / 8, 0);
        std::memcpy(out.data(), b.data(), b.size());
        return (u32)b.size();
    }
};
} // namespace

int main() {
    Table t;
    t.model(10, 0); /* the skin */
    t.clip("SkinFadeOut", nullptr, 11.667f);
    t.track(OSK_BODYFX_CUT, OSK_BODYFX_CUTOUT, {0, 3, 0, 0, 3.333f, 3, 0, 0, 10.333f, 255, 0, 0});
    t.clip("SkinGone", nullptr, 0.f);
    t.track(OSK_BODYFX_CUT, OSK_BODYFX_CUTOUT, {0, 255, 0, 0});
    t.model(20, 0); /* the skeleton */
    t.clip("UnderSkinFadeOut", nullptr, 25.f);
    t.track(OSK_BODYFX_GLOW, OSK_BODYFX_CUTOUT, {0, 0, 0, 0, 10, 2, 0, 0, 20, 0, 0, 0});
    t.track(OSK_BODYFX_GLOW_COLOR, OSK_BODYFX_CUTOUT, {0, 1, .5f, .25f});
    t.model(30, 77); /* blood */
    t.clip("BloodReset", nullptr, 0.f);
    t.track(OSK_BODYFX_CUT, OSK_BODYFX_CUTOUT, {0, 255, 0, 0});
    t.clip("HeadBleed01", nullptr, 1.f);
    t.track(OSK_BODYFX_CUT, OSK_BODYFX_CUTOUT, {0, 255, 0, 0, 1, 100, 0, 0});
    t.clip("BloodFade", "HeadBleed01", 2.f);
    t.track(OSK_BODYFX_CUT, OSK_BODYFX_CUTOUT, {0, 100, 0, 0, 2, 255, 0, 0});
    const u32 size = t.write();
    CHECK(osk_body_clips_use(t.out.data(), 20) != nullptr);
    CHECK(!osk_body_clips_known(n("SkinFadeOut")));
    CHECK(osk_body_clips_use(t.out.data(), size) == nullptr);
    CHECK(osk_body_clips_known(n("skinfadeout")));
    CHECK(!osk_body_clips_known(n("Skin")));
    CHECK(osk_body_clips_node(30) == 77 && osk_body_clips_node(31) == 0);

    OskBodyClip c;
    OskBodyLook k;
    osk_body_clip_begin(&c, 11);
    osk_body_clip_event(&c, n("SkinGone"), 0.f); /* a mesh the table does not have */
    CHECK(osk_body_clip_look(&c, OSK_BODYFX_CUTOUT, &k) == 0);

    osk_body_clip_begin(&c, 10);
    CHECK(osk_body_clip_look(&c, OSK_BODYFX_CUTOUT, &k) == 0);
    osk_body_clip_event(&c, n("SkinFadeOut"), 0.f);
    CHECK(osk_body_clip_look(&c, OSK_BODYFX_CUTOUT, &k) == 1);
    CHECK_NEAR(k.cut, 3.f, 1e-3f);
    CHECK(k.glow[0] < 0.f && k.alpha < 0.f && !k.holes);
    CHECK(osk_body_clip_look(&c, OSK_BODYFX_SOLID, &k) == 0); /* the pieces it does not speak of */
    c.age = 6.833f;
    osk_body_clip_look(&c, OSK_BODYFX_CUTOUT, &k);
    CHECK_NEAR(k.cut, 129.f, 0.2f);
    c.age = 500.f; /* over: nothing left, and so it stays */
    CHECK(osk_body_clip_look(&c, OSK_BODYFX_CUTOUT, &k) == -1);
    osk_body_clip_reset(&c); /* told again from a save, 6.833 s in */
    osk_body_clip_event(&c, n("SkinFadeOut"), 6.833f);
    osk_body_clip_look(&c, OSK_BODYFX_CUTOUT, &k);
    CHECK_NEAR(k.cut, 129.f, 0.2f);

    osk_body_clip_begin(&c, 20);
    osk_body_clip_event(&c, n("UnderSkinFadeOut"), 5.f);
    CHECK(osk_body_clip_look(&c, OSK_BODYFX_CUTOUT, &k) == 1);
    CHECK_NEAR(k.glow[0], 1.f, 1e-3f);
    CHECK_NEAR(k.glow[1], .5f, 1e-3f);
    CHECK_NEAR(k.glow[2], .25f, 1e-3f);

    osk_body_clip_begin(&c, 30);
    CHECK(osk_body_clip_look(&c, OSK_BODYFX_CUTOUT, &k) == -1); /* no wound yet */
    CHECK(!osk_body_clip_began(&c, OSK_BODYFX_CUTOUT));
    osk_body_clip_event(&c, n("BloodFade"), 0.f);               /* and one that is not there does not close */
    CHECK(c.clip->name == n("BloodReset"));
    osk_body_clip_event(&c, n("HeadBleed01"), 3.f);
    CHECK(osk_body_clip_look(&c, OSK_BODYFX_CUTOUT, &k) == 1);
    CHECK_NEAR(k.cut, 100.f, 1e-3f);
    osk_body_clip_event(&c, n("BloodFade"), 1.f);
    CHECK(osk_body_clip_began(&c, OSK_BODYFX_CUTOUT)); /* one that goes was there */
    osk_body_clip_look(&c, OSK_BODYFX_CUTOUT, &k);
    CHECK_NEAR(k.cut, 177.5f, 1e-3f);
    osk_body_clips_shutdown();
    if (!g_fail) std::printf("body_clips: ok\n");
    return g_fail;
}
