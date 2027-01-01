// Scenario 22: weapons that leave the hand, and people who run.
//   - disarmed, an enemy staggers, his weapon lies on the ground, he fights with his fists until he has fetched it
//   - taken from the ground, it is his no more: he goes on with his fists, and it is not on his body
//   - killed with it in his hand, it falls beside him and is still among his things; taken from there, it lies there no more
//   - Fear makes people run, not only animals
//   - Dismay frightens; paralysed, one falls and lies there until it is over, then gets up
//   - one word of Unrelenting Force staggers him where he stands, three throw him a long way off his feet, and the player too
//   - Slow Time: he is slowed to a tenth, the player to six tenths, and it lasts its seconds
#include "ingame_harness.h"

extern "C" {
#include "game/player_body.h"
#include "game/physics.h"
}

namespace {
constexpr u32 BANDIT = 0x1BCD8u, DISARM3 = 0x8BB29u, FEAR = 0x4DEEAu, SLOW_TIME3 = 0x48AD2u, PARALYZE = 0x5AD5Fu, FURY = 0x4DEEBu;
constexpr IgV3 AT = {4000.f, -20000.f, -5170.f};
u32 g_foe;
IgV3 feet(u32 ref) {
    OskActorState s;
    return osk_actors_get(ref, &s) ? IgV3{s.pos[0], s.pos[1], s.pos[2]} : IgV3{0, 0, 0};
}
enum { PELVIS = 5, HEAD = 36 }; // of the people's skeleton.hkx
IgV3 bone(int b) {
    OskActorInfo o;
    for (u32 i = 0; i < 512; i++)
        if (osk_actors_debug_info(i, &o) && o.ref_id == g_foe && o.model && (u32)b < o.bone_count) {
            const f32 *m = o.model + b * 12, c = cosf(o.heading) * o.scale, s = sinf(o.heading) * o.scale;
            return {o.pos[0] + c * m[3] + s * m[7], o.pos[1] - s * m[3] + c * m[7], o.pos[2] + o.scale * m[11]};
        }
    return {0, 0, 0};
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
    ig_until(9000, ig_arrived), ig_idle(60); // (1.2 s of real time for sharp textures)
    ig_console("tgm"), ig_console("killall"), ig_read_boxes(true);

    // ---- disarmed: he goes and gets it
    bandit(500.f);
    IG_CHECK(ig_until(900, fights), "a bandit comes with his weapon");
    const u32 arm = in_hand();
    const OskCombatant *c = osk_combatant_get(g_foe);
    const f32 blow = c->attack.weapon_damage;
    IG_CHECK(app_magic_spell_reaches(IG_PLAYER, DISARM3, g_foe, nullptr) > 0, "Disarm is on him");
    ig_idle(2);
    IG_CHECK(!in_hand() && lies() && lies()->form == arm && c->attack.unarmed, "%08x is on the ground, he has his fists (%.0f instead of %.0f)", arm, (double)c->attack.weapon_damage, (double)blow);
    ig_idle(25);
    if (lies()) ig_note("it lies %.0f from him", (double)ig_dist({lies()->pos[0], lies()->pos[1], lies()->pos[2]}, feet(g_foe)));
    IG_CHECK(ig_until(900, [&] { return in_hand() == arm; }) && !lies() && !c->attack.unarmed && c->attack.weapon_damage == blow, "he picks it up and has it again (%.0f)", (double)c->attack.weapon_damage);

    // ---- taken from the ground
    ig_until(300, fights);
    const s32 had = osk_inv_count(osk_inv_player(), arm), his0 = his(arm);
    app_magic_spell_reaches(IG_PLAYER, DISARM3, g_foe, nullptr);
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
    IG_CHECK(app_magic_spell_reaches(IG_PLAYER, FEAR, g_foe, nullptr) > 0, "Fear is on him");
    ig_idle(150);
    IG_CHECK(ig_dist(feet(g_foe), ig_player()) > d0 + 350.f, "he runs (from %.0f to %.0f)", (double)d0, (double)ig_dist(feet(g_foe), ig_player()));
    ig_console("killall"), ig_idle(60);

    // ---- Dismay
    bandit(500.f);
    ig_until(900, fights);
    for (u32 w : {0x3291Au, 0x3291Bu, 0x3291Cu}) osk_quest_set_word_state(ig_qs(), w, 3);
    osk_quest_add_spell(ig_qs(), IG_PLAYER, 0x2395Au, 1), ig_idle(40);
    ig_arm(IG_SHOUT, 0x2395Au), ig_fight(g_foe, IG_SHOUT, 300.f, 1);
    IG_CHECK(osk_combatant_get(g_foe)->mood & OSK_MOOD_FEAR, "a shout of Dismay frightens him");
    ig_console("killall"), ig_idle(60);

    // ---- paralysed
    bandit(500.f);
    ig_until(900, fights);
    IG_CHECK(app_magic_spell_reaches(IG_PLAYER, PARALYZE, g_foe, nullptr) > 0, "Paralyze is on him");
    {
        const f32 secs = osk_combatant_get(g_foe)->paralyze_t;
        const f32 stood = bone(HEAD).z - feet(g_foe).z;
        int n = 0, lay = 0, rose = 0;
        f32 jump = 0.f;
        IgV3 h = bone(HEAD), p = bone(PELVIS);
        for (; n < 1800 && (!n || osk_actors_is_getting_up(g_foe)); n++) {
            ig_step_at(bone(PELVIS), OskInput{}); // (out of sight his pose is not worked out every frame)
            const IgV3 h1 = bone(HEAD), p1 = bone(PELVIS);
            const f32 t = (f32)n * IG_DT, j = fmaxf(ig_dist(h, h1), ig_dist(p, p1));
            if (t > 2.f && t < secs - 0.2f && h1.z - feet(g_foe).z < 0.4f * stood) lay++;
            if (t > secs) { if (j > jump) jump = j; if (!rose && h1.z - feet(g_foe).z > 0.8f * stood) rose = n; }
            if (n % 30 == 0) ig_note("%.1f s: head %.0f pelvis %.0f above the feet, jump %.1f", (double)t, (double)(h1.z - feet(g_foe).z), (double)(p1.z - feet(g_foe).z), (double)j);
            h = h1, p = p1;
        }
        IG_CHECK((f32)lay * IG_DT > secs - 2.6f, "he lies on the ground for its %.0f s (%.1f)", (double)secs, (double)((f32)lay * IG_DT));
        IG_CHECK(rose && jump < 18.f, "then climbs up (standing after %.1f s, no jump: %.1f)", (double)((f32)rose * IG_DT), (double)jump);
        IG_CHECK(ig_until(600, fights), "and fights on");
    }
    ig_console("killall"), ig_idle(60);

    // ---- Unrelenting Force
    for (u32 words : {0x13E09u, 0x13F3Au}) {
        const bool all = words == 0x13F3Au;
        bandit(300.f);
        ig_until(900, fights);
        const IgV3 f = feet(g_foe), me = ig_player();
        const f32 d0 = ig_dist(f, me);
        IG_CHECK(app_magic_spell_reaches(IG_PLAYER, words, g_foe, nullptr) > 0, "%s of Unrelenting Force", all ? "all three words" : "one word");
        f32 up = 0.f, away = 0.f;
        int rises = 0, n = 0;
        for (; n < 450; n++) {
            ig_step(OskInput{});
            const f32 t = (f32)n * IG_DT;
            if (t < 2.5f) up = fmaxf(up, bone(PELVIS).z - f.z), away = fmaxf(away, ig_dist({bone(PELVIS).x, bone(PELVIS).y, f.z}, me) - d0);
            if (all && !rises && t > 1.f && !osk_actors_is_getting_up(g_foe)) rises = n;
            if (n % 15 == 0 && t < 7.f) ig_note("%.1f s: %.0f away, pelvis %.0f up", (double)t, (double)ig_dist(feet(g_foe), me), (double)(bone(PELVIS).z - f.z));
        }
        if (!all) IG_CHECK(away < 60.f, "he staggers where he stands (%.0f)", (double)away);
        else IG_CHECK(away > 400.f && up > 80.f && rises && rises < 360, // (from his front it takes half a second longer than from his back)
                       "he flies %.0f off, %.0f high, and stands again after %.1f s", (double)away, (double)up, (double)((f32)rises * IG_DT));
        if (all) {
            const IgV3 p0 = ig_player();
            IG_CHECK(app_magic_spell_reaches(g_foe, words, IG_PLAYER, nullptr) > 0, "and he shouts it at the player");
            int down = 0;
            f32 high = 0.f;
            for (int k = 0; k < 300; k++) {
                ig_step(OskInput{});
                down += osk_body_act_down(osk_app_combat_info()->action);
                high = fmaxf(high, ig_player().z - p0.z);
            }
            IG_CHECK(down > 60 && down < 270 && ig_dist(ig_player(), p0) > 300.f, "who flies %.0f, %.0f high, and is up after %.1f s", (double)ig_dist(ig_player(), p0), (double)high, (double)((f32)down * IG_DT));
        }
        ig_console("killall"), ig_idle(60);
    }

    // ---- set on each other, they stand apart
    {
        const u32 one = bandit(400.f), two = bandit(400.f);
        ig_console("player.moveto player"), ig_idle(20);
        IG_CHECK(app_magic_spell_reaches(IG_PLAYER, FURY, one, nullptr) > 0, "Fury is on one of two");
        int close = 0, n = 0;
        for (; n < 450 && !osk_actors_is_dead(one) && !osk_actors_is_dead(two); n++) {
            ig_step(OskInput{});
            const f32 d = ig_dist(feet(one), feet(two));
            if (n > 45) close += d < 44.f;
            if (n % 15 == 0) ig_note("%.1f s: %.0f apart, foes %08x %08x", (double)((f32)n * IG_DT), (double)d, osk_combatant_get(one)->foe, osk_combatant_get(two)->foe);
        }
        IG_CHECK(close < n / 20, "they fight an arm's length apart (%d of %d frames closer)", close, n);
    }
    ig_console("killall"), ig_idle(60);

    // ---- Call of Valor: a hero of Sovngarde comes, though no enemy is near
    for (u32 w : {0x51960u, 0x51961u, 0x51962u}) osk_quest_set_word_state(ig_qs(), w, 3);
    osk_quest_add_spell(ig_qs(), IG_PLAYER, 0x5196Au, 1), ig_idle(40);
    app_magic_set_voice_recovery(0.f);
    ig_arm(IG_SHOUT, 0x5196Au), ig_hold(OSK_BTN_SQUARE, 50), ig_idle(150);
    {
        u32 hero = 0;
        for (u32 r = 0xFF800001u; r < 0xFF800100u; r++) { // (what the player conjured)
            OskActorState st;
            if (osk_actors_get_loaded(r, &st)) hero = r, ig_note("%08x at %.0f %.0f %.0f", st.npc_id, (double)st.pos[0], (double)st.pos[1], (double)st.pos[2]);
        }
        IG_CHECK(hero, "Call of Valor brings a hero (%08x)", hero);
    }

    // ---- whatever can be carried falls when it is let go
    {
        u32 n = 0, bare = 0, form = 0;
        for (u32 f = 0x10000u; f < 0x120000u; f++) {
            OskItemInfo it;
            if (!osk_items_get(f, &it) || !it.model_key) continue;
            n++;
            if (!osk_phys_def(it.model_key)) bare++, form = f;
        }
        IG_CHECK(n > 3000 && bare < n / 20, "%u of %u items have no rigid body (%08x)", bare, n, form);
    }

    // ---- killed with it in his hand
    bandit(500.f);
    ig_until(900, fights);
    const u32 arm2 = in_hand();
    ig_console("killall"), ig_idle(60);
    IG_CHECK(osk_actors_is_dead(g_foe) && arm2 && lies() && lies()->form == arm2 && his(arm2) > 0, "dead, %08x lies beside him and is his", arm2);
    const std::vector<u8> save = ig_save();
    IG_CHECK(osk_app_load_state(save.data(), (u32)save.size()) == OSK_OK, "a save with it");
    ig_idle(1), ig_until(9000, ig_arrived), ig_idle(60);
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
    IG_CHECK(app_magic_spell_reaches(IG_PLAYER, SLOW_TIME3, IG_PLAYER, nullptr) > 0, "Slow Time");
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
