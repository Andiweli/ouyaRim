// T-LIGHTFADE: point-light slots never change a light's brightness by more than one fade step per frame.
#include "world/light_slots.h"
#include <cmath>
#include <cstdio>
#include <map>

static int fails;
#define CHECK(x) do { if (!(x)) { std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); fails++; } } while (0)

static const f32 kDt = 1.f / 60.f;

static u32 cands(f32 cam, OskLightCand *c) { // a street: a lamp every 300 units, range 1224, as osk_world_pick_lights
    u32 n = 0;
    for (int i = 0; i < 40; i++) {
        f32 d = std::fabs(cam - i * 300.f);
        if (d > 1224.f) continue;
        OskLightCand x{};
        x.id = (u64)i + 1;
        x.score = 1.f / (d + 50.f);
        x.l[0] = i * 300.f; x.l[3] = 200.f; x.l[4] = x.l[5] = x.l[6] = 1.f;
        f32 f = (1224.f - d) / 400.f;
        x.l[7] = f > 1.f ? 1.f : f;
        u32 j = n < OSK_LSLOT_CAND ? n++ : n - 1;
        while (j > 0 && c[j - 1].score < x.score) { c[j] = c[j - 1]; j--; }
        c[j] = x;
    }
    return n;
}

int main() {
    for (u32 slots = 1; slots <= 4; slots++) {
        OskLightSlots t;
        osk_light_slots_reset(&t);
        f32 out[4][8];
        OskLightCand c[OSK_LSLOT_CAND];
        std::map<int, f32> prev;
        f32 worst = 0;
        u32 bright_frames = 0;
        for (int fr = 0; fr < 1800; fr++) {
            f32 cam = 600.f + 220.f * fr * kDt; // a walk / jog down the street
            u32 n = osk_light_slots_update(&t, c, cands(cam, c), slots, fr ? kDt : -1.f, out);
            CHECK(n <= slots);
            std::map<int, f32> now;
            for (u32 i = 0; i < n; i++) {
                CHECK(now.count((int)out[i][0]) == 0); // a light is in one slot only
                now[(int)out[i][0]] = out[i][4];
                CHECK(out[i][4] >= 0.f && out[i][4] <= 1.f);
            }
            if (fr) {
                for (auto &kv : prev) worst = std::fmax(worst, std::fabs(kv.second - (now.count(kv.first) ? now[kv.first] : 0.f)));
                for (auto &kv : now) if (!prev.count(kv.first)) worst = std::fmax(worst, kv.second);
            }
            for (auto &kv : now) bright_frames += kv.second > 0.9f;
            prev = now;
        }
        CHECK(worst <= kDt / OSK_LSLOT_FADE_S + 0.02f); // no pop
        CHECK(bright_frames > 200);                    // and the lights do come on
    }
    { // two lights of nearly equal score do not swap back and forth
        OskLightSlots t;
        osk_light_slots_reset(&t);
        f32 out[4][8];
        u32 first = 0, other = 0;
        for (int fr = 0; fr < 300; fr++) {
            OskLightCand c[2] = {};
            for (u32 k = 0; k < 2; k++) { c[k].l[3] = 100; c[k].l[4] = 1; c[k].l[7] = 1; }
            c[0].id = (fr & 8) ? 2 : 1; c[1].id = (fr & 8) ? 1 : 2;
            c[0].score = 1.05f; c[1].score = 1.f;
            c[0].l[0] = (f32)c[0].id; c[1].l[0] = (f32)c[1].id;
            u32 n = osk_light_slots_update(&t, c, 2, 1, fr ? kDt : -1.f, out);
            CHECK(n == 1);
            if (out[0][0] == 1.f) first++; else other++;
        }
        CHECK(other == 0 && first == 300);
    }
    { // a place change takes the lights at once
        OskLightSlots t;
        osk_light_slots_reset(&t);
        f32 out[4][8];
        OskLightCand c[1] = {};
        c[0].id = 5; c[0].score = 1; c[0].l[3] = 100; c[0].l[4] = 1; c[0].l[7] = 1;
        CHECK(osk_light_slots_update(&t, c, 1, 2, -1.f, out) == 1 && out[0][4] == 1.f);
        c[0].id = 6;
        CHECK(osk_light_slots_update(&t, c, 1, 2, -1.f, out) == 1 && out[0][4] == 1.f);
    }
    { // T-LIGHTSETS at_once: arrivals and departures are instant, displacement and waiting fade
        OskLightSlots t;
        osk_light_slots_reset(&t);
        f32 out[4][8];
        auto mk = [](u64 id, f32 score) { OskLightCand c{}; c.id = id; c.score = score; c.l[0] = (f32)id; c.l[3] = 100; c.l[4] = 1; c.l[7] = 1; return c; };
        OskLightCand a[3] = {mk(1, 3), mk(2, 2), mk(3, 1)};
        CHECK(osk_light_slots_update2(&t, a, 1, 2, -1.f, 1, out) == 1 && out[0][4] == 1.f);
        CHECK(osk_light_slots_update2(&t, a, 2, 2, kDt, 1, out) == 2 && out[1][4] == 1.f); // 2 comes into view
        CHECK(osk_light_slots_update2(&t, a, 3, 2, kDt, 1, out) == 2);                     // 3 waits: no slot
        u32 n = osk_light_slots_update2(&t, a + 1, 2, 2, kDt, 1, out);                     // 1 leaves the view
        CHECK(n == 2);
        for (u32 i = 0; i < n; i++) {
            CHECK(out[i][0] != 1.f);
            if (out[i][0] == 3.f) CHECK(out[i][4] < 0.1f); // it was in view, dark: fades in
            if (out[i][0] == 2.f) CHECK(out[i][4] == 1.f);
        }
        a[2].score = 9; // displaces nothing: both already have a slot
        CHECK(osk_light_slots_update2(&t, a + 1, 2, 2, kDt, 1, out) == 2);
        OskLightCand d[3] = {mk(4, 20), mk(2, 2), mk(3, 1)};
        n = osk_light_slots_update2(&t, d, 3, 2, kDt, 1, out); // 4 arrives: 3 gives way, fading
        for (u32 i = 0; i < n; i++) CHECK(out[i][0] != 4.f);
    }
    if (!fails) std::printf("light_slots: ok\n");
    return fails != 0;
}
