// Scenario 47: large bodies are solid ("we end up inside the dragon"): the player walks at a standing dragon and a mammoth from
// all sides and is stopped where the original stops him; a dragon that comes down on him pushes him out; a sword reaches the
// dragon from there, and so do those who fight it with him.
#include "ingame_harness.h"

extern "C" {
#include "game/collision.h"
}

#include <cmath>
#include <string>

namespace {
constexpr u32 DRAGON = 0x1CA03, MAMMOTH = 0x101580, GUARD = 0x10E2BF;
constexpr IgV3 AT = {4000.f, -19000.f, -5000.f};
struct Way { const char *from; f32 x, y, h; };
constexpr f32 PI = 3.14159265f;
const Way WAYS[] = {{"the tail", 0.f, -1000.f, 0.f}, {"the head", 0.f, 1000.f, PI}, {"the west", -1000.f, 0.f, PI / 2}, {"the east", 1000.f, 0.f, -PI / 2}, {"the west, by the shoulder", -1000.f, 200.f, PI / 2}};

u32 stands(u32 base) {
    ig_stand(AT, 0.f), ig_idle(60);
    const f32 p[3] = {AT.x, AT.y, ig_player().z};
    ig_stand({AT.x, AT.y - 900.f, AT.z}, 0.f);
    const u32 r = osk_quest_spawn(ig_qs(), base, p, 0.f, 0);
    OskActorState s;
    ig_until(600, [&] { return osk_actors_get_loaded(r, &s) && s.cap_radius > 0.f; });
    return r;
}
// How deep somebody (the player) stands in the body.
f32 inside(const OskActorState &s, const f32 *who = nullptr) {
    const IgV3 me = ig_player();
    const f32 p[3] = {who ? who[0] : me.x, who ? who[1] : me.y, who ? who[2] : me.z};
    OskBodyRound c[40];
    const u32 n = osk_body_solid(s.body_solid, s.body_scale, s.pos, s.heading, p[2] + 22.f, p[2] + 106.f, 22.f, c, 40);
    f32 deep = 0.f;
    for (u32 i = 0; i < n; i++) deep = std::fmax(deep, c[i].radius + 22.f - std::hypot(p[0] - c[i].x, p[1] - c[i].y));
    return deep;
}
// How far past its middle he has come, the way he went.
f32 along(const Way &w, const OskActorState &s) {
    const IgV3 p = ig_player();
    return (p.x - s.pos[0]) * std::sin(w.h) + (p.y - s.pos[1]) * std::cos(w.h);
}
}

void ig_bodies(const std::string &data) {
    if (!ig_boot(data, IG_TAMRIEL, {AT.x, AT.y - 900.f, AT.z}, 0.f, 13.f)) { IG_CHECK(false, "the game starts in the hills"); return; }
    ig_until(900, ig_arrived), ig_idle(60);
    ig_console("tgm"), ig_console("killall"), ig_read_boxes(true), ig_idle(30);
    ig_console("tcai");
    ig_console("tai");
    for (const u32 base : {DRAGON, MAMMOTH}) {
        const u32 r = stands(base);
        const char *what = base == DRAGON ? "dragon" : "mammoth";
        OskActorState s{};
        osk_actors_get_loaded(r, &s);
        IG_CHECK(s.body_solid == (base == DRAGON ? 1 : 2), "a %s stands there (scale %.2f)", what, (double)s.body_scale);
        for (const Way &w : WAYS) {
            ig_stand({s.pos[0] + w.x, s.pos[1] + w.y, AT.z + 60.f}, w.h), ig_idle(40);
            OskInput in{};
            in.ly = 1.f;
            f32 deep = 0.f, far = 0.f;
            for (int i = 0; i < 30 * 4; i++) ig_step(in), deep = std::fmax(deep, inside(s)), far = std::fmax(far, along(w, s));
            const IgV3 p = ig_player();
            IG_CHECK(deep < 4.f && far < 330.f, "%s from %s: he stops %.0f %.0f from its middle, %.0f inside at the most", what, w.from, (double)(p.x - s.pos[0]), (double)(p.y - s.pos[1]), (double)deep);
        }
        if (base == DRAGON) { // his sword reaches it from where it stops him
            ig_console("tgm");
            for (const Way &w : {WAYS[1], WAYS[2]}) {
                const f32 was = ig_health(r);
                ig_arm(IG_SWORD);
                ig_stand({s.pos[0] + w.x, s.pos[1] + w.y, AT.z + 60.f}, w.h), ig_idle(40);
                OskInput in{};
                in.ly = 1.f;
                for (int i = 0; i < 90; i++) ig_step(in);
                for (int i = 0; i < 3; i++) ig_press(OSK_BTN_R, 24);
                IG_CHECK(ig_health(r) < was, "his sword reaches it from %s (%.0f -> %.0f)", w.from, (double)was, (double)ig_health(r));
            }
            ig_lower(), ig_console("tgm");
        }
        osk_quest_ref_set_disabled(ig_qs(), r, 1), ig_idle(60);
        { // it comes down on him
            ig_stand({AT.x, AT.y, AT.z}, 0.f), ig_idle(60);
            const IgV3 me = ig_player();
            const f32 on[3] = {me.x, me.y - 40.f, me.z};
            const u32 q = osk_quest_spawn(ig_qs(), base, on, 0.f, 0);
            ig_until(600, [&] { return osk_actors_get_loaded(q, &s) && s.cap_radius > 0.f; });
            ig_idle(90);
            IG_CHECK(inside(s) < 1.f && ig_dist(me, ig_player()) > 60.f, "a %s on top of him pushes him out (%.0f units, %.0f inside)", what, (double)ig_dist(me, ig_player()), (double)inside(s));
            osk_quest_ref_set_disabled(ig_qs(), q, 1), ig_idle(60);
        }
    }
    // ---- who fights it with him: they stop at its side as well, and their blows land
    ig_console("tai"), ig_console("tcai");
    ig_stand({AT.x - 1500.f, AT.y - 900.f, AT.z}, 0.f), ig_idle(60);
    ig_console("tim");
    const u32 d = stands(DRAGON);
    ig_stand({AT.x, AT.y + 900.f, AT.z}, 0.f);
    const f32 beside[3] = {AT.x - 600.f, AT.y + 500.f, AT.z + 20.f};
    const u32 guard = osk_quest_spawn(ig_qs(), GUARD, beside, 0.f, 0);
    f32 deep = 0.f, had = -1.f;
    int blows = 0, blade = 0;
    for (int i = 0; i < 30 * 300 && blows < 3; i++) {
        ig_step(OskInput{});
        OskActorState s, m;
        OskCombatant *w = osk_combatant_get(d), *c = osk_combatant_get(guard);
        if (!w || !c || !osk_actors_get_loaded(d, &s) || !osk_actors_get_loaded(guard, &m)) continue;
        c->av.cur[0] = c->av.base[0] = 5000.f;
        // it comes down near him and stays down; far off he would keep to his bow for good
        if (c->foe && i % 60 == 0 && std::hypot(m.pos[0] - s.pos[0], m.pos[1] - s.pos[1]) < 800.f) osk_actors_dragon_rend(d, 10.f);
        if (!s.flies) deep = std::fmax(deep, inside(s, m.pos));
        blade = c->foe && !c->ranged && !s.flies ? blade + 1 : 0;
        if (blade > 60 && w->av.cur[0] < had - 0.5f) { // (no arrow of his is under way any more)
            blows++;
            ig_note("%d s: a blow of %.0f from %.0f away", i / 30, (double)(had - w->av.cur[0]), (double)std::hypot(m.pos[0] - s.pos[0], m.pos[1] - s.pos[1]));
        }
        w->av.cur[0] = had = w->av.base[0];
    }
    IG_CHECK(blows >= 3, "a guard's sword reaches it as it lies on the ground (%d blows)", blows);
    IG_CHECK(deep < 25.f, "and he stands beside it, not in it (%.0f)", (double)deep);
    ig_shutdown();
}
