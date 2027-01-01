// Scenario 48: a bucket over a merchant's head (issue #189). Held by its bottom it hangs with the bottom up; put over the head
// it stays there, he does not see through it, and he sees again once it is off. What is his may be carried about: only taking it
// is a theft.
#include "ingame_harness.h"

extern "C" {
#include "game/physics.h"
}

#include <cmath>

namespace {
constexpr u32 TRADER = 0x133C9, LUCAN = 0x13487, BUCKET = 0x12FDF, SCALES = 0x5C004;
bool detected(u32 by) { // GetDetected(player), as the game's conditions ask it
    OskRecCond c{};
    c.op = OSK_COND_EQ, c.func = OSK_CF_GET_DETECTED, c.param1 = IG_PLAYER, c.value.f = 1.f, c.param3 = -1;
    OskCondCtx x{};
    x.subject = by;
    return osk_quest_cond_eval_list(ig_qs(), &c, 1, &x) != 0;
}
u32 slot_of(u32 form) {
    for (u32 i = 0; i < OSK_WITEMS_DROPPED_MAX; i++)
        if (const OskDroppedItem *d = osk_witems_dropped(i); d && d->form == form) return i;
    return ~0u;
}
struct Lies { IgV3 c; f32 up; }; // its middle; which way its own top points (1 up, -1 down)
bool lies(u32 slot, Lies *l) {
    f32 c[3], r, w[12];
    const u32 h = osk_phys_find((1ull << 40) | slot);
    if (!osk_phys_sphere(h, c, &r) || !osk_phys_matrix(h, w)) return false;
    *l = {{c[0], c[1], c[2]}, w[10] / std::sqrt(w[2] * w[2] + w[6] * w[6] + w[10] * w[10])};
    return true;
}
f32 flat(IgV3 a, const f32 *b) { return std::hypot(a.x - b[0], a.y - b[1]); }
}

void ig_bucket(const std::string &data) {
    if (!ig_boot(data, IG_TAMRIEL, {21960.f, -45600.f, 10.f}, 3.1f, 12.f)) { IG_CHECK(false, "the game starts"); return; }
    IG_CHECK(ig_travel(0, TRADER, {0.f, 0.f, 20.f}, 0.f), "in the Riverwood Trader");
    ig_until(900, ig_arrived), ig_read_boxes(true), ig_idle(240);
    ig_menus_close();
    OskActorState s{};
    ig_until(600, [&] { return osk_actors_get_loaded(LUCAN, &s); });
    ig_console("tai"), ig_console("tcai"); // (he stays where he stands)
    ig_idle(120);
    osk_actors_get_loaded(LUCAN, &s);
    ig_note("Lucan at %.0f %.0f %.0f looks %.2f, rests %d", (double)s.pos[0], (double)s.pos[1], (double)s.pos[2], (double)s.heading, s.rests);
    // before his eyes, where there is room
    IgV3 me{};
    f32 h = 0.f;
    bool room = false;
    for (int k = 0; k < 15 && !room; k++) {
        const f32 a = s.heading + 0.15f * (f32)((k + 1) / 2) * (k & 1 ? 1.f : -1.f);
        ig_stand({s.pos[0] + 110.f * std::sin(a), s.pos[1] + 110.f * std::cos(a), s.pos[2] + 10.f}, a + 3.14159265f), ig_idle(30);
        me = ig_player(), h = a + 3.14159265f;
        room = std::fabs(flat(me, s.pos) - 110.f) < 35.f && ig_ray_clear({s.pos[0], s.pos[1], s.pos[2] + 110.f}, {me.x, me.y, me.z + 110.f});
        ig_note("%d: %.0f %.0f %.0f, %.0f off, %s", k, (double)me.x, (double)me.y, (double)me.z, (double)flat(me, s.pos), room ? "room" : "none");
    }
    IG_CHECK(room, "there is room before him");
    IG_CHECK(ig_until(200, [&] { return detected(LUCAN); }), "he sees the player");
    const auto held = [](IgV3 *at) { f32 p[3]; if (!osk_phys_held(p)) return false; if (at) *at = {p[0], p[1], p[2]}; return true; };
    const auto grab = [&] { OskInput in{}; in.buttons = in.pressed = OSK_BTN_CROSS; ig_step(in), ig_hold(OSK_BTN_CROSS, 15), ig_idle(5); return held(nullptr); };
    // a bucket, dropped behind him, where there is room
    OskInventory *inv = osk_inv_player();
    osk_inv_add(inv, BUCKET, 1, 0);
    ig_stand({me.x, me.y, me.z + 5.f}, s.heading - 0.12f), ig_idle(30);
    osk_witems_drop((u32)osk_inv_find(inv, BUCKET), 1);
    ig_idle(200);
    const u32 slot = slot_of(BUCKET);
    Lies l{};
    IG_CHECK(slot != ~0u && lies(slot, &l), "a bucket lies there");
    ig_note("bucket at %.0f %.0f %.0f, up %.2f", (double)l.c.x, (double)l.c.y, (double)l.c.z, (double)l.up);
    { // from a step away, at its bottom
        const f32 dx = l.c.x - me.x, dy = l.c.y - me.y, n = std::hypot(dx, dy);
        if (n < 60.f) ig_stand({l.c.x - dx / n * 70.f, l.c.y - dy / n * 70.f, me.z + 5.f}, std::atan2(dx, dy)), ig_idle(20);
    }
    ig_aim({l.c.x, l.c.y, l.c.z - 8.f}, 60);
    IG_CHECK(ig_offered() == (0xFF000000u | slot), "and is offered (%08x)", (unsigned)ig_offered());
    IG_CHECK(grab(), "held: lifted");
    // turns round to him, not in a rush (out of a hand that is quicker than its force a thing slips, as in the original)
    const IgV3 stood = ig_player();
    const f32 to = std::atan2(s.pos[0] - stood.x, s.pos[1] - stood.y), from = std::atan2(l.c.x - stood.x, l.c.y - stood.y), turn = std::remainder(to - from, 6.2831853f);
    for (int i = 0; i < 200; i++) {
        const f32 a = from + turn * std::fmin(1.f, (f32)i / 150.f), up = std::fmin(1.f, (f32)i / 40.f);
        ig_step_at({stood.x + 120.f * std::sin(a), stood.y + 120.f * std::cos(a), stood.z + 20.f + 135.f * up}, OskInput{});
    }
    lies(slot, &l);
    IG_CHECK(held(nullptr) && l.up < -0.7f, "held by its bottom it hangs with the bottom up (%.2f)", (double)l.up);
    f32 head[12] = {};
    const auto head_now = [&] { return osk_actors_node_xform(LUCAN, osk_anim_name_hash("NPC Head [Head]"), head) != 0; };
    const auto put_over = [&] { // steps up until it is over his head, and lowers it
        f32 low = 0.f;
        for (int i = 0; i < 520; i++) {
            Lies b{};
            if (!head_now() || !lies(slot, &b) || !held(nullptr)) return false;
            const IgV3 p = ig_player();
            const f32 hx = head[3] - p.x, hy = head[7] - p.y, hd = std::hypot(hx, hy), bd = ((b.c.x - p.x) * hx + (b.c.y - p.y) * hy) / hd, off = std::hypot(b.c.x - head[3], b.c.y - head[7]);
            if (i == 320) low = 1.f;
            if (i > 320) low = std::fmin(45.f, low + 0.4f);
            if (i > 450) return off < 10.f;
            OskInput in{};
            in.ly = bd < hd - 2.f ? 0.35f : bd > hd + 2.f ? -0.35f : 0.f;
            ig_step_at({head[3], head[7], head[11] + 45.f - low}, in);
        }
        return false;
    };
    IG_CHECK(detected(LUCAN), "he still sees the player");
    OskItemInfo info;
    osk_items_get(BUCKET, &info);
    const OskPhysBody *def = osk_phys_def(info.model_key);
    const bool hollow = def && def->pieces > 1; // (data from before physics v7 has it solid: nothing goes into it)
    if (!hollow) ig_note("the bucket of this data is a solid lump: its converter was older than physics v7");
    if (hollow) {
    IG_CHECK(put_over(), "it is over his head");
    ig_press(OSK_BTN_CROSS, 1);
    IG_CHECK(!held(nullptr), "CROSS pressed and up again: let go");
    ig_idle(240);
    const auto on_him = [&] { return lies(slot, &l) && head_now() && osk_phys_on(osk_phys_find((1ull << 40) | slot)) && std::hypot(l.c.x - head[3], l.c.y - head[7]) < 16.f && l.c.z > head[11] - 10.f; };
    IG_CHECK(on_him(), "it stays over his head (%.0f %.0f %.0f, the head %.0f %.0f %.0f)", (double)l.c.x, (double)l.c.y, (double)l.c.z, (double)head[3], (double)head[7], (double)head[11]);
    IG_CHECK(ig_until(300, [&] { return !detected(LUCAN); }), "he does not see the player");
    IG_CHECK(!ig_until(300, [&] { return detected(LUCAN); }) && on_him(), "nor later");
    // off again
    ig_aim(l.c, 60);
    IG_CHECK(ig_offered() == (0xFF000000u | slot), "the bucket is offered (%08x)", (unsigned)ig_offered());
    ig_press(OSK_BTN_CROSS, 20);
    IG_CHECK(slot_of(BUCKET) == ~0u && osk_inv_count(inv, BUCKET) == 1, "pressed and let go at once: taken off him");
    IG_CHECK(ig_until(400, [&] { return detected(LUCAN); }), "and he sees again");
    } else ig_press(OSK_BTN_CROSS, 120);
    // his scales
    IgV3 at{};
    if (IG_CHECK(ig_ref(SCALES, &at), "his scales stand on the counter"); at.z > 0.f) {
        const u32 bounty = ig_crime().holds[OSK_HOLD_WHITERUN].bounty;
        IG_CHECK(ig_approach(SCALES), "they are offered (\"%s\")", ig_prompt().c_str());
        IG_CHECK(grab(), "and lifted");
        IgV3 up{}, me2 = ig_player();
        for (int i = 0; i < 60; i++) ig_step_at({at.x, at.y, me2.z + 150.f}, OskInput{});
        IG_CHECK(held(&up) && up.z > at.z + 20.f, "they come up (%.0f -> %.0f)", (double)at.z, (double)up.z);
        ig_idle(200); // (he looks about every one to two seconds)
        ig_press(OSK_BTN_CROSS, 90);
        IG_CHECK(!held(nullptr) && !osk_witems_is_taken(SCALES) && ig_crime().holds[OSK_HOLD_WHITERUN].bounty == bounty && !osk_dialogue_active(), "put back before his eyes: no theft (bounty %u)", (unsigned)ig_crime().holds[OSK_HOLD_WHITERUN].bounty);
    }
    ig_shutdown();
}
