// Scenario 55: a frame of a game played for a hundred hours costs about what one of a new game does. Everything a save
// collects is filled up here (the bag with every sort of letter, things moved, taken and dropped, containers opened, people
// dead, quests begun), and the same place is measured before and after each. What looks through all of a list for every
// thing it asks about shows here, and nowhere else: a new game's lists are empty (1.4: a letter in the bag cost 12 ms a frame).
#include "ingame_harness.h"
#include <algorithm>
#include <ctime>
#ifdef __APPLE__
#include <libproc.h>
#include <unistd.h>
#endif

namespace {
constexpr u32 SOLITUDE = 0x37EDF;
constexpr IgV3 MARKET = {-61127.f, 104453.f, -8334.f};

double spent() { // instructions (macOS: they do not depend on what else the computer does), else microseconds of the processor's time
#ifdef __APPLE__
    rusage_info_v4 r{};
    if (!proc_pid_rusage(getpid(), RUSAGE_INFO_V4, (rusage_info_t *)&r) && r.ri_instructions) return (double)r.ri_instructions;
#endif
    timespec t{};
    clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &t);
    return (double)t.tv_sec * 1e6 + (double)t.tv_nsec * 1e-3;
}
double frame_cost() { // the middle one of 15 stretches of 40 frames
    ig_stand(MARKET, 0.f);
    ig_idle(60);
    std::vector<double> c;
    for (int i = 0; i < 15; i++) {
        const double a = spent();
        ig_idle(40);
        c.push_back((spent() - a) / 40.);
    }
    std::sort(c.begin(), c.end());
    return c[c.size() / 2];
}
// as many things out of their places as a game keeps (the chunk of app_physics.c), all of them somewhere else
std::vector<u8> with_moved(const std::vector<u8> &save) {
    struct Head { u32 moved, moved_size, motion, pad; } h = {OSK_WORLD_PHYS_REFS, 0, 0, 0};
    struct Moved { u32 ref, cell, flags; f32 world[12]; };
    h.moved_size = sizeof(Moved);
    std::vector<u8> moved(sizeof h + h.moved * sizeof(Moved));
    memcpy(moved.data(), &h, sizeof h);
    for (u32 i = 0; i < h.moved; i++) {
        const Moved m = {0x00FE0000u + i, 0x16DF2u, 0, {1.f, 0.f, 0.f, 0.f, 0.f, 1.f, 0.f, 0.f, 0.f, 0.f, 1.f, 0.f}};
        memcpy(moved.data() + sizeof h + i * sizeof m, &m, sizeof m);
    }
    OskSaveImage img;
    if (osk_save_parse(save.data(), (u32)save.size(), &img) != OSK_OK) return {};
    std::vector<u8> out(save.size() + moved.size() + 1024);
    OskSaveWriter w;
    osk_save_writer_init(&w, out.data(), (u32)out.size());
    for (u32 at = sizeof(OskSaveHeader), n = 0; n < img.hdr->chunk_count; n++) {
        OskSaveChunk c;
        memcpy(&c, save.data() + at, sizeof c);
        if (c.fourcc != OSK_SAVE_CHUNK_PHYS) osk_save_put(&w, c.fourcc, c.version, save.data() + at + sizeof c, c.size);
        at += (u32)sizeof c + ((c.size + OSK_SAVE_ALIGN - 1u) & ~(OSK_SAVE_ALIGN - 1u));
    }
    osk_save_put(&w, OSK_SAVE_CHUNK_PHYS, 2, moved.data(), (u32)moved.size());
    OskSaveMeta m{};
    m.label = "grown", m.name = "Prisoner", m.race = 0x13746u, m.level = 40;
    m.world_form = img.hdr->world_form, m.interior_cell = img.hdr->interior_cell, m.game_hour = img.hdr->game_hour;
    memcpy(m.pos, img.hdr->pos, sizeof m.pos);
    out.resize(osk_save_finish(&w, &m));
    return out;
}
}

void ig_grown(const std::string &data) {
    if (!ig_boot(data, SOLITUDE, MARKET, 0.f, 12.f)) return;
    ig_console("tgm");
    ig_console("set timescale to 0");
    ig_hurry(true);
    ig_idle(300);
    const double first = frame_cost();
    ig_note("a new game: %.0f a frame", first);
    double before = first;
    const auto after = [&](const char *what) {
        const double c = frame_cost();
        IG_CHECK(c < before + first * 0.15, "%s: a frame costs %.0f%% of a new game's (%.0f%% before it)", what, 100. * c / first, 100. * before / first);
        before = std::max(before, c);
    };
    { // the bag
        u32 n = 0, named = 0;
        for (int pass = 0; pass < 2; pass++) // (those with somebody's name first)
            for (u32 f = 1; f < 0x110000u && n < 1000; f++) {
                OskItemInfo it;
                if (!osk_items_get_plain(f, &it) || (strchr(it.name, '<') != nullptr) != (pass == 0) || (pass && f % 7)) continue;
                osk_inv_add(osk_inv_player(), f, 1, 0), n++, named += pass == 0;
            }
        IG_CHECK(n > 900 && named >= 2, "%u sorts of things in the bag, %u with a name to fill in", n, named);
        after("a full bag");
    }
    { // what was taken, all over the world
        for (u32 i = 0; i < 12000; i++) osk_witems_set_taken(0x00FD0000u + i, 1);
        IG_CHECK(osk_witems_taken_count() >= 12000, "%u things taken", osk_witems_taken_count());
        after("12000 things taken");
    }
    { // what scripts and people moved, switched off and killed
        const OskRecTableHeader *h = (const OskRecTableHeader *)osk_quest_tables(ig_qs())->refl;
        const u32 *keys = (const u32 *)((const u8 *)osk_quest_tables(ig_qs())->refl + h->keys_offset);
        const f32 p[3] = {0.f, 0.f, 0.f};
        u32 n = 0;
        for (u32 i = 0; i < h->count && n < 1500; i += 7) {
            f32 at[3];
            u32 w = 0, c = 0;
            if (!osk_quest_ref_position(ig_qs(), keys[i], at, &w, &c) || w == SOLITUDE || !c) continue;
            osk_quest_ref_place(ig_qs(), keys[i], p, 0.f, 0, 0x16DF2), n++;
        }
        IG_CHECK(n > 500, "%u references put elsewhere", n);
        after("references put elsewhere");
    }
    { // containers gone through
        u32 n = 0;
        for (u32 i = 0; i < 1500; i++) {
            OskInventory *c = osk_loot_open(0x00FC0000u + i, 0, 0);
            if (c) osk_inv_add(c, 0xF, 1, 0), osk_loot_touch(0x00FC0000u + i), n++;
        }
        IG_CHECK(n >= 1500, "%u containers gone through", n);
        after("containers gone through");
    }
    { // errands: side and other quests with something to do, begun and not finished
        const OskQuestTables *t = osk_quest_tables(ig_qs());
        const OskRecTableHeader *h = (const OskRecTableHeader *)t->qust;
        const u32 *keys = (const u32 *)((const u8 *)t->qust + h->keys_offset);
        const OskRecQust *q = (const OskRecQust *)((const u8 *)t->qust + h->rows_offset);
        u32 n = 0;
        for (u32 i = 0; i < h->count && n < 60; i++)
            if (q[i].objectives.count && q[i].type >= 6 && !osk_quest_is_running(ig_qs(), keys[i])) n += osk_quest_start(ig_qs(), keys[i]) != 0;
        ig_idle(1200);
        IG_CHECK(n > 30, "%u errands begun", n);
        after("errands begun");
    }
    { // things moved by hand, in a save: as many as it keeps
        const std::vector<u8> s = with_moved(ig_save());
        const u32 done = ig_frame()->transitions_done;
        IG_CHECK(!s.empty() && osk_app_load_state(s.data(), (u32)s.size()) == OSK_OK && ig_settle(done), "the save with them loads");
        ig_idle(300);
        after("things moved by hand, and a save loaded");
    }
    IG_CHECK(before < first * 1.5, "all of it together: %.0f%% of a new game's", 100. * before / first);
    ig_budget("a grown game");
    ig_shutdown();
}
