// Scenario 14: what the player holds in front of himself (engine/app/app_grab.inc.h, engine/game/pull.h).
//   - CROSS pressed and let go takes the thing dropped before him; held, it comes up and follows the crosshair, also with the
//     button up again, through menus and with a drawn weapon; the next press lets it fall. Too far behind, it slips out
//   - a body is dragged by where it is held, lies still again afterwards, and CROSS pressed and let go searches it
//   - whoever drags a body walks
#include "ingame_harness.h"

extern "C" {
#include "game/physics.h"
}

static const u32 BANDIT = 0x0001BCD8u; // EncBandit01Melee1HNordM
static const u32 HELMET = 0x00012E4Du; // iron

static const OskDroppedItem *pile(u32 *slot) {
    for (u32 i = 0; i < OSK_WITEMS_DROPPED_MAX; i++)
        if (const OskDroppedItem *d = osk_witems_dropped(i); d && d->form == HELMET) return *slot = i, d;
    return nullptr;
}
static bool lies(u32 slot, IgV3 *at) {
    f32 c[3], r;
    if (!osk_phys_sphere(osk_phys_find((1ull << 40) | slot), c, &r)) return false;
    *at = {c[0], c[1], c[2]};
    return true;
}
static u32 limp(u32 ref) { // 0 no ragdoll, 1 falling, 2 just come to rest, 3 lies
    OskActorInfo ai;
    for (u32 i = 0; i < 256; i++)
        if (osk_actors_debug_info(i, &ai) && ai.ref_id == ref) return ai.ragdoll;
    return 0;
}
static IgV3 ahead(f32 hd, f32 dist, f32 up) {
    const IgV3 me = ig_player();
    return {me.x + dist * std::sin(hd), me.y + dist * std::cos(hd), me.z + up};
}
// Stands before it, near enough to reach it.
static void near_to(IgV3 at) {
    const IgV3 me = ig_player();
    const f32 dx = at.x - me.x, dy = at.y - me.y, l = std::sqrt(dx * dx + dy * dy);
    if (l > 1.f) ig_stand({at.x - dx / l * 90.f, at.y - dy / l * 90.f, me.z + 10.f}, std::atan2(dx, dy));
    ig_idle(30);
}

void ig_grab(const std::string &data) {
    const IgV3 at = {23950.f, -42700.f, -31.f};
    const f32 hd = 0.6f;
    if (!ig_boot(data, IG_TAMRIEL, at, hd, 12.f)) { IG_CHECK(false, "the game starts by Riverwood"); return; }
    ig_read_boxes(true);
    ig_console("tcai"); // (a bear lives there)
    ig_idle(90);
    OskInventory *inv = osk_inv_player();
    OskInput hold{};
    hold.buttons = OSK_BTN_CROSS;

    // ---- a thing
    for (int tap = 0; tap < 2; tap++) {
        if (!tap) osk_inv_add(inv, HELMET, 1, 0), osk_witems_drop((u32)osk_inv_find(inv, HELMET), 1);
        const s32 n = osk_inv_count(inv, HELMET);
        ig_idle(120);
        u32 slot = 0;
        IgV3 c{}, d{};
        IG_CHECK(pile(&slot) && lies(slot, &c), "the helmet lies there");
        near_to(c);
        ig_aim(c, 60);
        IG_CHECK(ig_offered() == (0xFF000000u | slot), "and is offered (%08x)", (unsigned)ig_offered());
        if (tap) {
            ig_press(OSK_BTN_CROSS, 6);
            IG_CHECK(!pile(&slot) && osk_inv_count(inv, HELMET) == n + 1, "pressed and let go: taken (%d)", (int)osk_inv_count(inv, HELMET));
            break;
        }
        OskInput press = hold;
        press.pressed = OSK_BTN_CROSS;
        ig_step(press);
        for (int i = 0; i < 20; i++) ig_step(hold);
        IG_CHECK(pile(&slot) != nullptr, "held: not taken");
        const IgV3 up = ahead(hd + 0.5f, 120.f, 120.f);
        for (int i = 0; i < 60; i++) ig_step_at(up, hold);
        IG_CHECK(lies(slot, &d) && d.z > c.z + 40.f && ig_dist(c, d) > 50.f, "it comes up with the crosshair (%.0f %.0f %.0f -> %.0f %.0f %.0f)", (double)c.x, (double)c.y,
                 (double)c.z, (double)d.x, (double)d.y, (double)d.z);
        IG_CHECK(ig_prompt().empty(), "nothing is offered with it in hand (%s)", ig_prompt().c_str());
        const IgV3 far = ig_player();
        ig_hold(0, 40, 0.f, 1.f);
        lies(slot, &d);
        f32 h[3];
        IG_CHECK(osk_phys_held(h) && ig_dist(far, ig_player()) > 250.f && ig_dist(ig_player(), d) < 260.f, "and goes along at a run, the button up (%.0f units, it is %.0f off)",
                 (double)ig_dist(far, ig_player()), (double)ig_dist(ig_player(), d));
        ig_idle(60);
        ig_press(OSK_BTN_START, 60);
        const bool menu = osk_ui_screen() != OSK_UI_NONE;
        ig_menus_close(), ig_idle(30);
        IG_CHECK(menu && osk_phys_held(h), "a menu does not take it out of his hand");
        ig_arm(IG_SWORD, 0x00012EB7u), ig_idle(30);
        IG_CHECK(osk_phys_held(h), "nor do raised hands");
        ig_lower(), ig_idle(60);
        lies(slot, &d);
        press.pressed = OSK_BTN_CROSS;
        ig_step(press), ig_hold(OSK_BTN_CROSS, 20);
        IG_CHECK(osk_phys_held(h), "CROSS down: still held");
        ig_idle(1);
        IG_CHECK(!osk_phys_held(h), "up again: let go");
        ig_idle(150);
        IgV3 e{};
        IG_CHECK(lies(slot, &e) && e.z < d.z - 30.f, "let go, it falls (%.0f -> %.0f)", (double)d.z, (double)e.z);
        IG_CHECK(osk_inv_count(inv, HELMET) == n && !osk_phys_awake(osk_phys_find((1ull << 40) | slot)), "and lies still, not taken");
        near_to(e);
        ig_aim(e, 60);
        ig_step(press), ig_hold(OSK_BTN_CROSS, 15);
        IG_CHECK(osk_phys_held(h), "held once more");
        const IgV3 me = ig_player();
        ig_stand({me.x + 200.f, me.y, me.z}, 0.f);
        ig_idle(3);
        IG_CHECK(!osk_phys_held(h), "too far from where he wants it, it slips out of his hand");
        ig_idle(200);
        lies(slot, &e);
        ig_stand(at, hd);
        ig_aim(e, 60);
    }

    // ---- a body
    ig_stand({at.x + 200.f, at.y, at.z}, hd);
    ig_idle(30);
    const IgV3 p = ahead(hd, 130.f, 10.f);
    const f32 pos[3] = {p.x, p.y, p.z};
    const u32 ref = osk_quest_spawn(ig_qs(), BANDIT, pos, hd, 0);
    ig_until(600, [&] { OskActorState s; return osk_actors_get_loaded(ref, &s) && osk_combatant_get(ref); });
    if (OskCombatant *c = osk_combatant_get(ref)) c->flags |= OSK_CBT_F_DEAD, c->av.cur[OSK_AV_HEALTH] = 0.f;
    osk_actors_command(ref, OSK_ACTOR_CMD_DIE);
    ig_idle(240);
    OskActorState a{}, b{};
    IG_CHECK(osk_actors_get_loaded(ref, &a) && a.dead && limp(ref) > 1, "a dead bandit lies there (rag %u)", (unsigned)limp(ref));
    const IgV3 lying = {a.pos[0], a.pos[1], a.pos[2] + 8.f};
    near_to(lying);
    ig_aim(lying, 60);
    IG_CHECK(ig_offered() == ref, "the body is offered (%08x, %s)", (unsigned)ig_offered(), ig_prompt().c_str());
    // it is where its limbs are, not a pillar as tall as he was: the air above it is nobody's
    for (const char *bone : {"NPC Head [Head]", "NPC Pelvis [Pelv]", "NPC L Foot [Lft ]", "NPC R Foot [Rft ]", "NPC Spine2 [Spn2]"}) {
        f32 m[12];
        if (!osk_actors_node_xform(ref, osk_anim_name_hash(bone), m)) { IG_CHECK(false, "no %s", bone); continue; }
        ig_stand({m[3] - 100.f, m[7], at.z}, 0.f);
        const u32 on = ig_aim({m[3], m[7], m[11]}, 60);
        IG_CHECK(on == ref, "%s at (%.0f %.0f, %.0f up) is offered (%08x)", bone, (double)m[3], (double)m[7], (double)(m[11] - a.pos[2]), (unsigned)on);
        const u32 above = ig_aim({m[3], m[7], m[11] + 70.f}, 60);
        IG_CHECK(above != ref, "and 70 above it nothing is (%08x)", (unsigned)above);
    }
    near_to(lying);
    ig_aim(lying, 60);
    OskInput press = hold;
    press.pressed = OSK_BTN_CROSS;
    ig_step(press);
    for (int i = 0; i < 15; i++) ig_step(hold);
    const IgV3 from = ig_player();
    OskInput back{};
    back.ly = -1.f;
    for (int i = 0; i < 90; i++) {
        ig_step(back);
        if (i % 15 == 0 && osk_actors_get_loaded(ref, &b)) ig_note("%d: he %.0f, the body %.0f %.0f %.0f, held %08x", i, (double)ig_dist(from, ig_player()), (double)b.pos[0], (double)b.pos[1], (double)b.pos[2], (unsigned)limp(ref));
    }
    osk_actors_get_loaded(ref, &b);
    const f32 walked = ig_dist(from, ig_player()), dragged = ig_dist({a.pos[0], a.pos[1], 0.f}, {b.pos[0], b.pos[1], 0.f});
    IG_CHECK(dragged > 60.f, "the body comes along (%.0f units, he went %.0f)", (double)dragged, (double)walked);
    IG_CHECK(walked > 100.f && walked < 3.f * 120.f, "at a walk (%.0f units in 3 s)", (double)walked);
    ig_press(OSK_BTN_CROSS, 300);
    osk_actors_get_loaded(ref, &a);
    IG_CHECK(limp(ref) > 1, "and lies still again (rag %u)", (unsigned)limp(ref));
    if (osk_actors_get_loaded(ref, &a)) IG_CHECK(!osk_actors_floor_gone(a.pos, 200.f) && limp(ref) > 1, "something beside it goes: it lies on, the ground is there");
    const IgV3 now = {a.pos[0], a.pos[1], a.pos[2] + 8.f};
    near_to(now);
    ig_aim(now, 60);
    ig_press(OSK_BTN_CROSS, 30);
    IG_CHECK(osk_ui_screen() != OSK_UI_NONE, "pressed and let go: its things are shown");
    ig_menus_close();
    ig_budget("carrying");
    ig_shutdown();
}
