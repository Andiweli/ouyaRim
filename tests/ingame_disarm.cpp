// Scenario 22: weapons that leave the hand, and people who run.
//   - disarmed, an enemy staggers, his weapon lies on the ground, he fights with his fists until he has fetched it
//   - taken from the ground, it is his no more: he goes on with his fists, and it is not on his body
//   - killed with it in his hand, it falls beside him and is still among his things; taken from there, it lies there no more
//   - Fear makes people run, not only animals
//   - Slow Time: he is slowed to a tenth, the player to six tenths, and it lasts its seconds
#include "ingame_harness.h"

namespace {
constexpr u32 BANDIT = 0x1BCD8u, DISARM3 = 0x8BB29u, FEAR = 0x4DEEAu, SLOW_TIME3 = 0x48AD2u;
constexpr IgV3 AT = {4000.f, -20000.f, -5170.f};
u32 g_foe;
IgV3 feet(u32 ref) {
    OskActorState s;
    return osk_actors_get(ref, &s) ? IgV3{s.pos[0], s.pos[1], s.pos[2]} : IgV3{0, 0, 0};
}
u32 bandit(f32 away) {
    const IgV3 p = ig_player();
    const f32 pos[3] = {p.x, p.y + away, p.z + 10.f};
    const u32 ref = osk_quest_spawn(ig_qs(), BANDIT, pos, 3.14f, 0);
    ig_until(600, [&] { OskActorState s; return osk_actors_get_loaded(ref, &s) && osk_combatant_get(ref); });
    return g_foe = ref;
}
u32 in_hand() { OskActorHeard o; return osk_actors_heard(g_foe, &o) && o.armed ? o.weapon : 0; }
const OskDroppedItem *lies() { const u32 i = osk_witems_fallen_of(g_foe); return i ? osk_witems_dropped(i - 1u) : nullptr; }
s32 his(u32 form) {
    OskInventory *bag = osk_loot_open(g_foe, BANDIT, OSK_CONT_KIND_CORPSE);
    return bag ? osk_inv_count(bag, form) : 0;
}
bool fights() { return in_hand() && osk_combatant_get(g_foe)->flags & OSK_CBT_F_IN_COMBAT; }
}

void ig_disarm(const std::string &data) { // 22
    if (!ig_boot(data, IG_TAMRIEL, AT, 0.f, 13.f)) { IG_CHECK(false, "the game starts in the hills"); return; }
    ig_until(900, ig_arrived), ig_idle(60);
    ig_console("tgm"), ig_console("killall"), ig_read_boxes(true);

    // ---- disarmed: he goes and gets it
    bandit(500.f);
    IG_CHECK(ig_until(900, fights), "a bandit comes with his weapon");
    const u32 arm = in_hand();
    const OskCombatant *c = osk_combatant_get(g_foe);
    const f32 blow = c->attack.weapon_damage;
    IG_CHECK(app_magic_script_cast(IG_PLAYER, DISARM3, g_foe, nullptr) > 0, "Disarm is on him");
    ig_idle(2);
    IG_CHECK(!in_hand() && lies() && lies()->form == arm && c->attack.unarmed, "%08x is on the ground, he has his fists (%.0f instead of %.0f)", arm, (double)c->attack.weapon_damage, (double)blow);
    ig_idle(25);
    if (lies()) ig_note("it lies %.0f from him", (double)ig_dist({lies()->pos[0], lies()->pos[1], lies()->pos[2]}, feet(g_foe)));
    IG_CHECK(ig_until(900, [&] { return in_hand() == arm; }) && !lies() && !c->attack.unarmed && c->attack.weapon_damage == blow, "he picks it up and has it again (%.0f)", (double)c->attack.weapon_damage);

    // ---- taken from the ground
    ig_until(300, fights);
    const s32 had = osk_inv_count(osk_inv_player(), arm), his0 = his(arm);
    app_magic_script_cast(IG_PLAYER, DISARM3, g_foe, nullptr);
    ig_idle(3);
    if (const OskDroppedItem *d = lies()) {
        OskWorldItemTarget t{};
        t.type = OSK_WTARGET_DROPPED, t.ref = 0xFF000000u | (osk_witems_fallen_of(g_foe) - 1u), t.base = d->form, t.count = 1;
        osk_witems_take(&t);
    }
    IG_CHECK(!lies() && osk_inv_count(osk_inv_player(), arm) == had + 1 && his(arm) == his0 - 1 && his0 > 0, "taken from the ground, he has %d of %d", (int)his(arm), (int)his0);
    ig_idle(300);
    IG_CHECK(!in_hand() && c->attack.unarmed && c->flags & OSK_CBT_F_IN_COMBAT, "he fights on without");

    // ---- frightened
    const f32 d0 = ig_dist(feet(g_foe), ig_player());
    IG_CHECK(app_magic_script_cast(IG_PLAYER, FEAR, g_foe, nullptr) > 0, "Fear is on him");
    ig_idle(150);
    IG_CHECK(ig_dist(feet(g_foe), ig_player()) > d0 + 500.f, "he runs (from %.0f to %.0f)", (double)d0, (double)ig_dist(feet(g_foe), ig_player()));
    ig_console("killall"), ig_idle(60);

    // ---- killed with it in his hand
    bandit(500.f);
    ig_until(900, fights);
    const u32 arm2 = in_hand();
    ig_console("killall"), ig_idle(60);
    IG_CHECK(osk_actors_is_dead(g_foe) && arm2 && lies() && lies()->form == arm2 && his(arm2) > 0, "dead, %08x lies beside him and is his", arm2);
    const std::vector<u8> save = ig_save();
    IG_CHECK(osk_app_load_state(save.data(), (u32)save.size()) == OSK_OK, "a save with it");
    ig_until(900, ig_arrived), ig_idle(60);
    IG_CHECK(lies() && lies()->form == arm2, "it lies there after loading");
    if (OskInventory *bag = osk_loot_open(g_foe, BANDIT, OSK_CONT_KIND_CORPSE)) {
        osk_inv_transfer(bag, (u32)osk_inv_find(bag, arm2), 1, osk_inv_player(), 0);
        osk_loot_touch(g_foe);
    }
    IG_CHECK(!lies(), "taken from his body, it is gone from the ground");

    // ---- Slow Time
    auto walks = [] { const IgV3 p = ig_player(); ig_hold(0, 30, 0.f, 1.f); return ig_dist(p, ig_player()); };
    ig_stand(AT, 0.f), ig_lower(), ig_idle(60);
    const f32 run = walks();
    IG_CHECK(app_magic_script_cast(IG_PLAYER, SLOW_TIME3, IG_PLAYER, nullptr) > 0, "Slow Time");
    const OskAppFrame *f = ig_step(OskInput{});
    IG_CHECK(f->dt < IG_DT * 0.95f && f->dt > IG_DT * 0.5f, "the world slows down, not at once (%.2f)", (double)(f->dt / IG_DT));
    int frames = 1;
    for (; frames < 60; frames++) f = ig_step(OskInput{});
    IG_CHECK(fabsf(f->dt / IG_DT - 0.1f) < 0.005f, "to a tenth (%.3f)", (double)(f->dt / IG_DT));
    ig_stand(AT, 0.f), ig_idle(20);
    const f32 slow = walks();
    frames += 50;
    IG_CHECK(fabsf(slow / run - 0.6f) < 0.06f, "the player runs at six tenths (%.0f a second instead of %.0f)", (double)slow, (double)run);
    for (; frames < 1200 && app_magic_time_scale() < 1.f; frames++) ig_step(OskInput{});
    IG_CHECK(fabsf((f32)frames * IG_DT - 16.f) < 0.3f, "it is over after %.1f s", (double)((f32)frames * IG_DT));
    ig_stand(AT, 0.f), f = ig_idle(30);
    IG_CHECK(f->dt == IG_DT && fabsf(walks() / run - 1.f) < 0.3f, "then all is as before");
    ig_shutdown();
}
