// Scenario 41: placed things can be taken: looked at, prompted, in the pack after a press.
#include "ingame_harness.h"
extern "C" {
#include "game/collision.h"
}

namespace {
struct Thing { u32 cell, ref, lid; const char *name; }; // lid: the case it is in
constexpr Thing THINGS[] = {
    {0xB6BE6, 0x109821, 0, "Clairvoyance in Embershard Mine"},
    {0x58B4C, 0x8E8FD, 0, "Staubin's diary, half under him"},
    {0x352C7, 0x8CA24, 0, "a lockpick beside the troll on the table"},
    {0x30313, 0x30322, 0x33EF6, "a book in a display case of the Dwemer Museum"},
    {0x165A0, 0xD590B, 0xD58DE, "the dagger in a small case at Whiterun's stables"},
    {0x240B7, 0xB1469, 0, "the robes in Silus Vesuius's case"},
    {0x2954C, 0xEAD43, 0, "the sword over it"},
    {0x2954C, 0xEAD42, 0, "Conjure Flame Atronach under a sword in Korvanjund"},
};
IgV3 entry(u32 cell) {
    switch (cell) {
    case 0x58B4C: return {-2411.f, 5380.f, -100.f}; // (not on the dead man)
    case 0x352C7: return {2500.f, 3420.f, 270.f};
    case 0x30313: return {4080.f, -4950.f, 220.f};
    case 0x165A0: return {-104.f, 470.f, 60.f};
    case 0x240B7: return {900.f, -584.f, 270.f};
    case 0x2954C: return {743.f, -512.f, -110.f};
    default: return {724.f, 1711.f, 8300.f};
    }
}
void take(const Thing &t) {
    IgV3 at;
    if (!ig_ref(t.ref, &at)) { IG_CHECK(false, "%s is there", t.name); return; }
    if (t.lid) {
        char c[40];
        std::snprintf(c, sizeof c, "prid %08x", (unsigned)t.lid), ig_console(c), ig_console("unlock"), ig_console("prid");
        IG_CHECK(ig_approach(t.lid) || ig_approach(t.lid, 40.f), "%s: the case is offered (\"%s\")", t.name, ig_prompt().c_str());
        ig_press(OSK_BTN_CROSS, 90);
    }
    const bool near = ig_approach(t.ref);
    IG_CHECK(near, "%s is offered from somewhere around it (last: %08X \"%s\")", t.name, (unsigned)ig_offered(), ig_prompt().c_str());
    if (!near) return;
    const std::string says = ig_prompt();
    const u32 base = osk_app_item_info()->target_base;
    const s32 had = osk_inv_count(osk_inv_player(), base);
    ig_press(OSK_BTN_CROSS, 40);
    if (says.find("Read") != std::string::npos) ig_until(900, [] { return osk_ui_screen() == OSK_UI_BOOK; });
    if (osk_ui_screen() == OSK_UI_BOOK) ig_menu_up(OSK_UI_BOOK), ig_idle(20);
    for (int k = 0; k < 6 && osk_ui_screen() == OSK_UI_BOOK; k++) ig_press(OSK_BTN_CROSS, 40); // read, and taken out of the menu (once its pages are there)
    ig_menus_close(), ig_idle(20);
    IG_CHECK(osk_inv_count(osk_inv_player(), base) > had && osk_witems_is_taken(t.ref), "%s is taken (\"%s\")", t.name, says.c_str());
}
// For looking into what a sweep found (scripts/world_sweep.py --only take): IG_LIST = a file of "<cell or 0> <world> <x> <y> <z> <ref>".
// From where around it can its middle be seen, and what does the crosshair say there?
void probe(const char *list) {
    std::FILE *f = std::fopen(list, "r");
    unsigned cell, world, ref, last = 1;
    IgV3 p;
    while (f && std::fscanf(f, "%x %x %f %f %f %x", &cell, &world, &p.x, &p.y, &p.z, &ref) == 6) {
        IgV3 at;
        const OskWorldCell *c;
        u32 index;
        if (cell != last || !cell) ig_travel(world, cell, p, 0.f), ig_idle(20);
        last = cell;
        if (!ig_ref(ref, &at, &c, &index)) { std::printf("PROBE %08X absent\n", ref); continue; }
        const f32 *s = c->refs[index].sphere;
        int clear = 0, hit = 0;
        std::map<u32, int> other;
        f32 walls = 0.f;
        std::string wall;
        for (int up = -1; up < 6; up++)
            for (int k = 0; k < 16; k++)
                for (const f32 d : {60.f, 110.f, 150.f}) {
                    const f32 h = (f32)k * (f32)M_PI / 8.f, t = (f32)up * 0.25f;
                    const f32 eye[3] = {s[0] + d * std::cos(t) * std::sin(h), s[1] + d * std::cos(t) * std::cos(h), s[2] + d * std::sin(t)};
                    const f32 dir[3] = {(s[0] - eye[0]) / d, (s[1] - eye[1]) / d, (s[2] - eye[2]) / d};
                    OskRayHit r;
                    const OskCollisionWorld *col = osk_app_collision();
                    const f32 wall_at = osk_collision_raycast(col, eye, dir, 214.f, &r) ? r.distance : 1e9f;
                    if (wall_at < d - s[3] - 2.f) { walls += 1.f; char w[24]; std::snprintf(w, sizeof w, " %08X", (unsigned)r.owner); if (wall.size() < 60 && wall.find(w) == std::string::npos) wall += w; continue; }
                    clear++;
                    OskWorldItemTarget o;
                    if (osk_witems_pick(eye, dir, 150.f, wall_at, &o) && o.ref == ref) hit++;
                    else other[o.ref]++;
                }
        std::string rest;
        for (const auto &o : other) { char b[64]; IgV3 q{}; const OskWorldCell *oc; u32 oi; std::snprintf(b, sizeof b, " %08X(%08X)x%d", (unsigned)o.first, o.first && ig_ref(o.first, &q, &oc, &oi) ? (unsigned)oc->refs[oi].base_form_id : 0u, o.second); rest += b; }
        std::printf("PROBE %08X enabled %d taken %d sphere %.0f %.0f %.0f r %.1f placed %.0f %.0f %.0f: seen %d, offered %d; instead%s; walled %.0f by%s\n", ref, (int)osk_world_ref_enabled(c->id, index), osk_witems_is_taken(ref), (double)s[0], (double)s[1], (double)s[2], (double)s[3],
                    (double)at.x, (double)at.y, (double)at.z, clear, hit, rest.c_str(), (double)walls, wall.c_str());
    }
    if (f) std::fclose(f);
}
}

void ig_pickup(const std::string &data) {
    if (!ig_boot(data, IG_TAMRIEL, {19700.f, -44700.f, 0.f}, 0.f, 13.f)) { IG_CHECK(false, "the game starts"); return; }
    ig_until(900, ig_arrived), ig_idle(30), ig_read_boxes(true), ig_hurry(true);
    ig_console("tgm");
    if (const char *list = std::getenv("IG_LIST")) { probe(list); ig_shutdown(); return; }
    const char *only = std::getenv("IG_ONLY");
    for (const Thing &t : THINGS) {
        if (only && !std::strstr(t.name, only)) continue;
        IG_CHECK(ig_travel(0, t.cell, entry(t.cell), 0.f), "to %s", t.name);
        ig_idle(60);
        take(t);
    }
    ig_shutdown();
}
