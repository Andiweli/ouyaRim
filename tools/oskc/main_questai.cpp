// osk-questai: quest AI tables (packages, alias/scene/NPC package lists, trigger volumes, teleport doors, AI refs)
// -> quest_ai.osk. Owner: T-QUEST. Layout: shared/include/osk/records_ai.h. Separate pak (HANDOFF data-hazard rule:
// own tables in own paks); the engine mounts it when present (engine/quest/quest_app.c).
//
//   osk-questai --data <Skyrim/Data> --out <dir>/quest_ai.osk [--plugins Skyrim.esm,Update.esm]
//       Writes quest_ai.osk (atomic temp + rename) and quest_ai_report.txt next to it.
//   --dump 0xFORM[,0xFORM...]  also prints the PKAI / TRIG / DOOR / AREF rows of those forms (debug).
#include "plugin_list.h"
#include "ai_records.h"
#include "esm_reader.h"

#include "common/pak_writer.h"
#include <osk/hash.h>
#include <osk/pak.h>
#include <osk/records.h>
#include <osk/records_ai.h>

#include <cstdlib>
#include <vector>

#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <unistd.h>

#include "strings_table.h"

using namespace osk;

static const void *table(const ai::Result &r, u32 fourcc) {
    u64 k = osk_synth_key(OSK_ASSET_RECORDS, OSK_REC_KIND_TABLE, fourcc, 0);
    for (const auto &p : r.payloads)
        if (p.key == k) return p.bytes.data();
    return nullptr;
}

static void dump(const ai::Result &r, u32 form) {
    static const char *kProc[] = {"none", "Travel", "Escort", "Follow", "FollowTo", "Patrol", "Wander", "Sandbox", "Sit",
                                  "Sleep", "Eat", "UseIdleMarker", "Activate", "Acquire", "HoldPosition", "Wait", "Guard",
                                  "ForceGreet", "Say", "UseWeapon", "UseMagic", "Shout", "Flee", "Find", "KeepAnEyeOn",
                                  "LockDoors", "UnlockDoors", "Orbit", "Hover", "FlightGrab", "DialogueActivate", "other"};
    static const char *kIn[] = {"none", "Bool", "Float", "Int", "Location", "SingleRef", "TargetSel", "ObjList", "Topic"};
    const void *pk = table(r, OSK_FOURCC('P', 'K', 'A', 'I'));
    if (const OskRecPkai *p = pk ? (const OskRecPkai *)osk_rec_find(pk, form) : nullptr) {
        std::printf("PKAI %08X proc %s type %u speed %u flags %x pkdt %08x quest %08X tmpl %08X cond %u+%u sched m%d dow%d d%u "
                    "h%d min%d dur%d\n", form, kProc[p->proc], p->type, p->speed, p->flags, p->pkdt_flags, p->quest,
                    p->root_template, p->cond.first, p->cond.count, p->month, p->day_of_week, p->date, p->hour, p->minute,
                    p->duration);
        const OskRecPkaiLeaf *lv = (const OskRecPkaiLeaf *)osk_rec_list(pk, p->leaves, 5);
        const OskRecPkaiInput *in = (const OskRecPkaiInput *)osk_rec_list(pk, p->inputs, 4);
        for (u32 i = 0; i < p->leaves.count; i++) {
            std::printf("  leaf %u %s branch %u depth %u flags %x cond %u+%u inputs:", i, kProc[lv[i].proc], lv[i].branch,
                        lv[i].depth, lv[i].flags, lv[i].cond.first, lv[i].cond.count);
            for (u32 j = 0; j < lv[i].input_count; j++) {
                const OskRecPkaiInput &x = in[lv[i].input_first + j];
                std::printf(" [#%u %s sub %u a %08X b %d c %u]", x.index, kIn[x.kind < 9 ? x.kind : 0], x.sub, x.a, x.b, x.c);
            }
            std::printf("\n");
        }
    }
    if (const void *t = table(r, OSK_FOURCC('T', 'R', 'I', 'G')))
        if (const OskRecTrig *g = (const OskRecTrig *)osk_rec_find(t, form))
            std::printf("TRIG %08X base %08X world %08X cell %08X flags %x pos %.0f %.0f %.0f half %.0f %.0f %.0f\n", form,
                        g->base, g->world, g->cell, g->flags, g->pos[0], g->pos[1], g->pos[2], g->half[0], g->half[1], g->half[2]);
    if (const void *t = table(r, OSK_FOURCC('D', 'O', 'O', 'R')))
        if (const OskRecDoor *g = (const OskRecDoor *)osk_rec_find(t, form))
            std::printf("DOOR %08X world %08X cell %08X -> door %08X world %08X cell %08X pos %.0f %.0f %.0f flags %x\n", form,
                        g->world, g->cell, g->dest_door, g->dest_world, g->dest_cell, g->dest_pos[0], g->dest_pos[1],
                        g->dest_pos[2], g->flags);
    if (const void *t = table(r, OSK_FOURCC('D', 'N', 'A', 'V')))
        if (const OskRecDoorNav *g = (const OskRecDoorNav *)osk_rec_find(t, form))
            std::printf("DNAV %08X stand %u arrive %u flags %x\n", form, g->stand, g->arrive, g->flags);
    if (const void *t = table(r, OSK_FOURCC('A', 'R', 'E', 'F')))
        if (const OskRecAiRef *g = (const OskRecAiRef *)osk_rec_find(t, form)) {
            std::printf("AREF %08X base %08X world %08X cell %08X flags %x pos %.0f %.0f %.0f param %.1f linked:", form,
                        g->base, g->world, g->cell, g->flags, g->pos[0], g->pos[1], g->pos[2], g->param);
            const u32 *l = osk_rec_list(t, g->linked, 2);
            for (u32 i = 0; i < g->linked.count; i++) std::printf(" %08X->%08X", l[2 * i], l[2 * i + 1]);
            std::printf("\n");
        }
    for (u32 fc : {OSK_FOURCC('Q', 'A', 'P', 'K'), OSK_FOURCC('S', 'C', 'A', 'P'), OSK_FOURCC('N', 'P', 'K', 'G')})
        if (const void *t = table(r, fc))
            if (const OskRecList *l = (const OskRecList *)osk_rec_find(t, form)) {
                u32 w = fc == OSK_FOURCC('N', 'P', 'K', 'G') ? 1 : 2;
                const u32 *v = osk_rec_list(t, *l, w);
                std::printf("%.4s %08X:", (const char *)&fc, form);
                for (u32 i = 0; i < l->count; i++)
                    if (w == 2) std::printf(" %u:%08X", v[2 * i], v[2 * i + 1]); else std::printf(" %08X", v[i]);
                std::printf("\n");
            }
}

int main(int argc, char **argv) {
    std::string dumps, data_dir, out, plugins_arg = "Skyrim.esm,Update.esm", lang = "English";
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : std::string(); };
        if (a == "--data") data_dir = next();
        else if (a == "--out") out = next();
        else if (a == "--plugins") plugins_arg = next();
        else if (a == "--lang") lang = next();
        else if (a == "--dump") dumps = next();
        else { std::fprintf(stderr, "usage: osk-questai --data <Skyrim/Data> --out <dir>/quest_ai.osk [--plugins a.esm,b.esm] [--lang English]\n"); return 2; }
    }
    if (data_dir.empty() || out.empty()) { std::fprintf(stderr, "--data and --out required\n"); return 2; }
    auto t0 = std::chrono::steady_clock::now();
    esm::LoadOrder lo;
    esm::StringTables st;  // T-QUEST8: names of activators
    std::string err;
    size_t p = 0;
    plugins_arg = osk::esm::resolve_plugins_or_die(data_dir, plugins_arg);  // auto / @plugins.txt / masters first
    while (p <= plugins_arg.size()) {
        size_t c = plugins_arg.find(',', p);
        if (c == std::string::npos) c = plugins_arg.size();
        std::string name = plugins_arg.substr(p, c - p);
        p = c + 1;
        if (name.empty()) continue;
        if (!lo.add_file(data_dir + "/" + name, &err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
        st.load_for_plugin(data_dir + "/Strings", name, lang);
    }
    lo.set_strings(&st);
    if (!lo.build(&err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
    ai::Result res;
    if (!ai::convert_ai(lo, res, &err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
    if (!dumps.empty()) {
        for (char *q = &dumps[0]; *q;) {
            char *e;
            u32 f = (u32)std::strtoul(q, &e, 16);
            dump(res, f);
            q = *e ? e + 1 : e;
        }
        return 0;
    }
    std::string tmp = out + ".tmp." + std::to_string((long)getpid());
    PakWriter w;
    if (!w.open(tmp, 0xA1000001u)) { std::fprintf(stderr, "cannot write %s\n", tmp.c_str()); return 1; }
    size_t bytes = 0;
    for (const auto &pl : res.payloads) {
        if (!w.add(pl.key, pl.type, pl.bytes.data(), pl.bytes.size(), pl.name)) std::fprintf(stderr, "warning: duplicate %s\n", pl.name.c_str());
        bytes += pl.bytes.size();
    }
    if (!w.finish()) { std::fprintf(stderr, "pak write failed\n"); std::remove(tmp.c_str()); return 1; }
    if (std::rename(tmp.c_str(), out.c_str()) != 0) { std::fprintf(stderr, "rename %s failed\n", tmp.c_str()); return 1; }
    double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    char tail[160];
    std::snprintf(tail, sizeof tail, "timing: %.2fs; %zu payloads, %zu bytes\n", secs, res.payloads.size(), bytes);
    res.report += tail;
    std::string dir = ".";
    if (size_t s = out.find_last_of('/'); s != std::string::npos) dir = out.substr(0, s);
    if (FILE *f = std::fopen((dir + "/quest_ai_report.txt").c_str(), "w")) { std::fputs(res.report.c_str(), f); std::fclose(f); }
    std::fputs(res.report.c_str(), stdout);
    std::printf("wrote %s\n", out.c_str());
    return 0;
}
