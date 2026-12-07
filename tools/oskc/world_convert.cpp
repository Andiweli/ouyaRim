// Worldspace conversion: CELL/REFR/LAND of one WRLD -> OSKW + OSKC + OSKL payloads. See world_convert.h.
#include "world_convert.h"

#include "terrain_convert.h"
#include "world_math.h"

#include <osk/hash.h>
#include <osk/mesh.h>
#include <osk/pak.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <unordered_map>

namespace osk {
namespace world {

using esm::Record;
using esm::RecordData;
using esm::tag;

namespace {

void appendf(std::string &s, const char *fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    int n = std::vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    if (n > 0) s.append(buf, std::min<size_t>((size_t)n, sizeof buf - 1));
}

std::string lower(std::string s) {
    for (auto &c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

size_t align_up(size_t v, size_t a) { return (v + a - 1) & ~(a - 1); }

// Base object classification ------------------------------------------------------------------
enum BaseKind { BK_UNKNOWN, BK_RENDER, BK_MARKER, BK_NOMODEL_SKIP };

struct BaseInfo {
    u32 type = 0;
    std::string edid;
    std::string model;          // normalised meshes/... ('' = none)
    u16 ref_flags = 0;
    BaseKind kind = BK_UNKNOWN;
    bool is_light = false;
    u32 light_radius = 0;
    u8 light_color[4] = {};
    u32 light_flags = 0;
    f32 light_fade = 1.f;
};

bool type_has_world_model(u32 t) {
    static const u32 types[] = {tag("STAT"), tag("MSTT"), tag("TREE"), tag("FLOR"), tag("FURN"), tag("DOOR"),
                                tag("CONT"), tag("ACTI"), tag("TACT"), tag("LIGH"), tag("ADDN"), tag("MISC"),
                                tag("WEAP"), tag("ARMO"), tag("BOOK"), tag("ALCH"), tag("INGR"), tag("KEYM"),
                                tag("SLGM"), tag("AMMO"), tag("SCRL"), tag("IDLM"), tag("APPA"), tag("NOTE")};
    for (u32 x : types) if (x == t) return true;
    return false;
}

bool model_looks_like_marker(const std::string &m) {
    // meshes/marker_*.nif, meshes/markers/..., meshes/editor/... (all editor-only geometry)
    size_t s = m.find_last_of('/');
    std::string file = s == std::string::npos ? m : m.substr(s + 1);
    // Furniture/idle/critter markers (e.g. furniture/wallleanmarker.nif, critters/crittermarkersmall.nif,
    // autoloadmarker01.nif) are invisible in game. Visible clutter such as clutter/civilwar/cwmapmarkers02.nif
    // (war-table pieces) is excluded by the clutter/ folder test.
    if (file.find("marker") != std::string::npos && m.find("/clutter/") == std::string::npos) return true;
    return file.compare(0, 6, "marker") == 0 || file.compare(0, 7, "xmarker") == 0 ||
           m.find("/markers/") != std::string::npos || m.compare(0, 14, "meshes/marker/") == 0 ||
           m.compare(0, 15, "meshes/markers/") == 0 || m.compare(0, 14, "meshes/editor/") == 0;
}

struct MapMarker {
    u32 form_id;
    std::string name;
    f32 pos[3];
    int gx, gy;
    u8 type;
};

struct RefOut {
    OskCellRef r{};
    int gx = 0, gy = 0;
    const BaseInfo *base = nullptr;
    bool has_light = false;
    OskCellLight light{};
    bool enable_parent = false;
};

struct CellInfo {
    const Record *rec = nullptr;
    u32 form_id = 0;
    int gx = 0, gy = 0;
    u16 data_flags = 0;
    std::string edid, name;
    f32 water = 0;
    bool has_water_height = false;
    u8 ambient[4] = {}, directional[4] = {}, fog_near[4] = {}, fog_far[4] = {};
    f32 fog_near_d = 0, fog_far_d = 0;
    u32 ltmp = 0;
    const Record *land = nullptr;
};

}  // namespace

// ---------------------------------------------------------------------------------------------
bool MeshPakBounds::open(const std::string &path, std::string *err) {
    FILE *f = std::fopen(path.c_str(), "rb");
    if (!f) { if (err) *err = "cannot open mesh pak " + path; return false; }
    OskPakHeader h{};
    if (std::fread(&h, sizeof h, 1, f) != 1 || h.magic != OSK_PAK_MAGIC) {
        std::fclose(f);
        if (err) *err = "not an OSKP: " + path;
        return false;
    }
    std::vector<OskPakEntry> toc(h.entry_count);
    std::fseek(f, (long)h.toc_offset, SEEK_SET);
    if (h.entry_count && std::fread(toc.data(), sizeof(OskPakEntry), toc.size(), f) != toc.size()) {
        std::fclose(f);
        if (err) *err = "short TOC read";
        return false;
    }
    for (const auto &e : toc) {
        if (e.type != OSK_ASSET_MESH || e.flags != 0 || e.size < sizeof(OskMeshHeader)) continue;
        OskMeshHeader mh{};
        std::fseek(f, (long)e.offset, SEEK_SET);
        if (std::fread(&mh, sizeof mh, 1, f) != 1 || mh.magic != OSK_MESH_MAGIC) continue;
        spheres_[e.key] = {mh.sphere[0], mh.sphere[1], mh.sphere[2], mh.sphere[3]};
    }
    std::fclose(f);
    return true;
}

bool MeshPakBounds::sphere(u64 key, f32 out[4]) const {
    auto it = spheres_.find(key);
    if (it == spheres_.end()) return false;
    for (int i = 0; i < 4; i++) out[i] = it->second[i];
    return true;
}

// ---------------------------------------------------------------------------------------------
bool convert_world(const esm::LoadOrder &lo, const Options &opt, Result &out, std::string *err) {
    auto fail = [&](const std::string &m) { if (err) *err = m; return false; };
    out = Result();
    std::string &rep = out.report;

    const Record *wrld = lo.find_by_editor_id(tag("WRLD"), opt.world);
    if (!wrld) return fail("worldspace not found: " + opt.world);
    const u32 W = wrld->form_id;
    out.world_form_id = W;
    RecordData wd;
    if (!lo.read(*wrld, wd, err)) return false;
    f32 default_land = -2048.f, default_water = 0.f;
    if (const auto *s = wd.find(tag("DNAM")); s && s->size >= 8) {
        std::memcpy(&default_land, s->data, 4);
        std::memcpy(&default_water, s->data + 4, 4);
    }
    std::string world_edid = wd.zstring(tag("EDID"));
    appendf(rep, "== OSK world conversion report ==\nworld %s form 0x%08X (from %s) default land %.1f water %.1f\n",
            world_edid.c_str(), W, lo.plugins()[wrld->plugin]->name.c_str(), default_land, default_water);
    appendf(rep, "region x[%d..%d] y[%d..%d] (%d cells)\n", opt.min_x, opt.max_x, opt.min_y, opt.max_y,
            (opt.max_x - opt.min_x + 1) * (opt.max_y - opt.min_y + 1));

    auto in_region = [&](int x, int y) { return x >= opt.min_x && x <= opt.max_x && y >= opt.min_y && y <= opt.max_y; };

    MeshPakBounds bounds;
    if (!opt.mesh_pak.empty()) {
        std::string e;
        if (bounds.open(opt.mesh_pak, &e)) appendf(rep, "mesh pak %s: %zu mesh spheres\n", opt.mesh_pak.c_str(), bounds.size());
        else appendf(rep, "mesh pak %s: NOT USED (%s)\n", opt.mesh_pak.c_str(), e.c_str());
    } else {
        appendf(rep, "mesh pak: none (bounding spheres are placeholders, flag 0x%04X)\n", OSK_REFF_SPHERE_ESTIMATED_B2);
    }

    // ---- pass 1: cells, lands, ref candidates (winners only) -------------------------------------
    std::map<std::pair<int, int>, CellInfo> cells;       // exterior cells by grid
    std::unordered_map<u32, std::pair<int, int>> cell_grid;  // cell form id -> grid
    std::unordered_map<u32, const Record *> land_by_cell;
    std::vector<const Record *> refr_recs;
    std::map<std::string, int> other_ref_types;
    u32 persistent_cell = 0;
    int persistent_cell_dups = 0;
    bool persistent_cell_has_xclc = false;
    int deleted_refs = 0, cells_total = 0;
    RecordData d;
    for (const Record &r : lo.records()) {
        if (r.parent_world != W) continue;
        if (r.type != tag("CELL") && r.type != tag("REFR") && r.type != tag("LAND") && r.type != tag("ACHR") &&
            r.type != tag("PGRE") && r.type != tag("PHZD") && r.type != tag("NAVM") && r.type != tag("PMIS") &&
            r.type != tag("PARW") && r.type != tag("PBEA") && r.type != tag("PFLA") && r.type != tag("PCON") &&
            r.type != tag("PBAR") && r.type != tag("PHZD"))
            continue;
        if (lo.winner(r.form_id) != &r) continue;
        if (r.type == tag("CELL")) {
            if (r.deleted()) continue;
            if (!lo.read(r, d, err)) return false;
            CellInfo ci;
            ci.rec = &r;
            ci.form_id = r.form_id;
            const auto *xclc = d.find(tag("XCLC"));
            if (const auto *s = d.find(tag("DATA")); s && s->size >= 1) {
                ci.data_flags = s->data[0];
                if (s->size >= 2) ci.data_flags |= (u16)(s->data[1] << 8);
            }
            // The worldspace's persistent cell is flagged persistent (0x400) and has no meaningful grid
            // (it may carry XCLC 0,0); never let it replace the real exterior cell at that grid.
            if (!xclc || xclc->size < 8 || (r.flags & esm::REC_PERSISTENT)) {
                if (persistent_cell && persistent_cell != r.form_id) persistent_cell_dups++;
                persistent_cell = r.form_id;
                persistent_cell_has_xclc = xclc != nullptr;
                continue;
            }
            s32 gx, gy;
            std::memcpy(&gx, xclc->data, 4);
            std::memcpy(&gy, xclc->data + 4, 4);
            ci.gx = gx;
            ci.gy = gy;
            cells_total++;
            cell_grid[r.form_id] = {gx, gy};
            if (!in_region(gx, gy)) continue;
            ci.edid = d.zstring(tag("EDID"));
            ci.name = lo.lstring(r, d, tag("FULL"));
            if (const auto *s = d.find(tag("XCLW")); s && s->size >= 4) {
                f32 w;
                std::memcpy(&w, s->data, 4);
                if (std::fabs(w) < 1e8f) { ci.water = w; ci.has_water_height = true; }
            }
            if (const auto *s = d.find(tag("XCLL")); s && s->size >= 20) {
                std::memcpy(ci.ambient, s->data, 4);
                std::memcpy(ci.directional, s->data + 4, 4);
                std::memcpy(ci.fog_near, s->data + 8, 4);
                std::memcpy(&ci.fog_near_d, s->data + 12, 4);
                std::memcpy(&ci.fog_far_d, s->data + 16, 4);
                if (s->size >= 76) std::memcpy(ci.fog_far, s->data + 72, 4);
            }
            if (const auto *s = d.find(tag("LTMP")); s && s->size >= 4) {
                u32 f;
                std::memcpy(&f, s->data, 4);
                ci.ltmp = lo.resolve(r.plugin, f);
            }
            cells[{gx, gy}] = ci;
        } else if (r.type == tag("LAND")) {
            if (!r.deleted() && r.parent_cell) land_by_cell[r.parent_cell] = &r;
        } else if (r.type == tag("REFR")) {
            if (r.deleted()) { deleted_refs++; continue; }
            refr_recs.push_back(&r);
        } else {
            other_ref_types[esm::tag_str(r.type)]++;
        }
    }
    for (auto &kv : cells) {
        auto it = land_by_cell.find(kv.second.form_id);
        if (it != land_by_cell.end()) kv.second.land = it->second;
    }
    appendf(rep, "world cells with grid: %d, persistent world cell 0x%08X (xclc %d, extra persistent cells %d), "
                 "REFR (winning, not deleted): %zu, deleted: %d\n",
            cells_total, persistent_cell, persistent_cell_has_xclc ? 1 : 0, persistent_cell_dups, refr_recs.size(), deleted_refs);
    for (const auto &kv : other_ref_types)
        appendf(rep, "  non-REFR placed records (not converted): %s x%d\n", kv.first.c_str(), kv.second);

    // ---- base forms (lazy) ----------------------------------------------------------------------
    std::unordered_map<u32, BaseInfo> bases;
    std::map<std::string, int> unknown_base_types;
    auto base_info = [&](u32 fid) -> const BaseInfo * {
        auto it = bases.find(fid);
        if (it != bases.end()) return &it->second;
        BaseInfo bi;
        const Record *br = lo.winner(fid);
        if (br && !br->deleted()) {
            bi.type = br->type;
            RecordData bd;
            if (lo.read(*br, bd)) {
                bi.edid = bd.zstring(tag("EDID"));
                std::string m = bd.zstring(br->type == tag("ARMO") ? tag("MOD2") : tag("MODL"));
                if (!m.empty()) bi.model = esm::normalize_asset_path(m, "meshes/");
                if (br->type == tag("LIGH")) {
                    bi.is_light = true;
                    if (const auto *s = bd.find(tag("DATA")); s && s->size >= 16) {
                        std::memcpy(&bi.light_radius, s->data + 4, 4);
                        std::memcpy(bi.light_color, s->data + 8, 4);
                        std::memcpy(&bi.light_flags, s->data + 12, 4);
                    }
                    if (const auto *s = bd.find(tag("FNAM")); s && s->size >= 4) std::memcpy(&bi.light_fade, s->data, 4);
                }
            }
            u32 t = br->type;
            // Editor-only placements: idle markers, sound markers, acoustic spaces, marker STATs.
            if (t == tag("IDLM") || t == tag("SOUN") || t == tag("ASPC") || (t == tag("STAT") && (br->flags & esm::REC_STAT_MARKER)) ||
                (!bi.model.empty() && model_looks_like_marker(bi.model))) {
                bi.kind = BK_MARKER;
                bi.ref_flags |= OSK_REFF_MARKER;
            } else if (type_has_world_model(t)) {
                bi.kind = bi.model.empty() ? BK_NOMODEL_SKIP : BK_RENDER;
            } else {
                bi.kind = BK_UNKNOWN;
            }
            if (t == tag("LIGH")) bi.ref_flags |= OSK_REFF_LIGHT;
            if (t == tag("DOOR")) bi.ref_flags |= OSK_REFF_DOOR;
            if (t == tag("ACTI") || t == tag("TACT")) bi.ref_flags |= OSK_REFF_ACTIVATOR;
            if (t == tag("CONT")) bi.ref_flags |= OSK_REFF_CONTAINER;
            if (t == tag("TREE") || t == tag("FLOR")) bi.ref_flags |= OSK_REFF_FLORA;
        }
        return &(bases[fid] = bi);
    };

    // ---- pass 2: references --------------------------------------------------------------------
    std::vector<RefOut> refs;
    std::vector<MapMarker> map_markers;
    int grid_mismatch = 0, no_data = 0, enable_parents = 0, persistent_seen = 0;
    std::map<std::string, int> ref_plugin_hist;  // plugin providing the winning REFR (region only)
    for (const Record *rp : refr_recs) {
        const Record &r = *rp;
        bool persistent_group = r.group_kind == esm::GRP_CELL_PERSISTENT;
        auto cg = cell_grid.find(r.parent_cell);
        bool cell_has_grid = cg != cell_grid.end();
        // Temporary refs of out-of-region cells can be skipped without reading.
        if (!persistent_group && cell_has_grid && !in_region(cg->second.first, cg->second.second)) continue;
        if (!lo.read(r, d, err)) return false;
        f32 data[6];
        if (!d.get(tag("DATA"), data)) { no_data++; continue; }
        int gx, gy;
        int pgx = grid_of(data[0]), pgy = grid_of(data[1]);
        bool is_map_marker = d.find(tag("XMRK")) != nullptr;
        if (is_map_marker) {
            MapMarker mm{r.form_id, lo.lstring(r, d, tag("FULL")), {data[0], data[1], data[2]}, pgx, pgy, 0};
            if (const auto *s = d.find(tag("TNAM")); s && s->size >= 1) mm.type = s->data[0];
            map_markers.push_back(mm);
        }
        if (persistent_group || !cell_has_grid) {
            gx = pgx;
            gy = pgy;
            if (persistent_group) persistent_seen++;
        } else {
            gx = cg->second.first;
            gy = cg->second.second;
            if (gx != pgx || gy != pgy) grid_mismatch++;
        }
        if (!in_region(gx, gy)) continue;
        if (persistent_group) out.total_persistent_reassigned++;
        ref_plugin_hist[lo.plugins()[r.plugin]->name]++;
        RefOut ro;
        ro.gx = gx;
        ro.gy = gy;
        u32 base_local = 0;
        d.get(tag("NAME"), base_local);
        ro.r.form_id = r.form_id;
        ro.r.base_form_id = lo.resolve(r.plugin, base_local);
        ro.base = base_info(ro.r.base_form_id);
        std::memcpy(ro.r.pos, data, 12);
        std::memcpy(ro.r.rot, data + 3, 12);
        f32 scale = 1.f;
        d.get(tag("XSCL"), scale);
        ro.r.scale = scale;
        u16 fl = ro.base->ref_flags;
        if (r.flags & esm::REC_PERSISTENT) fl |= OSK_REFF_PERSISTENT;
        if (r.flags & esm::REC_INITIALLY_DISABLED) fl |= OSK_REFF_DISABLED;
        if (r.flags & esm::REC_VISIBLE_DISTANT) fl |= OSK_REFF_VISIBLE_DISTANT;
        if (is_map_marker) fl |= OSK_REFF_MARKER;
        if (d.find(tag("XESP"))) { ro.enable_parent = true; enable_parents++; }
        ro.r.flags = fl;
        skyrim_ref_matrix(ro.r.pos, ro.r.rot, scale, ro.r.world);
        ro.r.mesh_index = 0xFFFF;
        if (ro.base->is_light) {
            ro.has_light = true;
            ro.light.form_id = r.form_id;
            std::memcpy(ro.light.pos, ro.r.pos, 12);
            f32 rad = (f32)ro.base->light_radius;
            f32 xrds;
            if (d.get(tag("XRDS"), xrds) && xrds > 0) rad = xrds;
            ro.light.radius = rad;
            ro.light.color[0] = ro.base->light_color[0];
            ro.light.color[1] = ro.base->light_color[1];
            ro.light.color[2] = ro.base->light_color[2];
            ro.light.color[3] = (u8)(ro.base->light_flags & 0xFF);
            ro.light.fade = ro.base->light_fade;
        }
        refs.push_back(ro);
    }
    appendf(rep, "persistent refs in world: %d, assigned to region cells by position: %d; temporary refs whose position lies outside their cell: %d; "
                 "refs without DATA: %d; refs with enable parent (XESP, not stored in v1): %d\n",
            persistent_seen, out.total_persistent_reassigned, grid_mismatch, no_data, enable_parents);

    appendf(rep, "region refs by winning plugin:");
    for (const auto &kv : ref_plugin_hist) appendf(rep, " %s:%d", kv.first.c_str(), kv.second);
    appendf(rep, "\n");

    // ---- LTEX resolution ----------------------------------------------------------------------
    std::unordered_map<u32, std::pair<std::string, std::string>> ltex_cache;  // diffuse, normal
    int ltex_default_used = 0, ltex_missing_txst = 0;
    auto ltex_paths = [&](u32 ltex) -> const std::pair<std::string, std::string> & {
        auto it = ltex_cache.find(ltex);
        if (it != ltex_cache.end()) return it->second;
        std::pair<std::string, std::string> p{opt.default_land_texture, ""};
        const Record *lr = ltex ? lo.winner(ltex) : nullptr;
        if (!lr) {
            ltex_default_used++;
        } else {
            RecordData ld;
            u32 txst = 0;
            if (lo.read(*lr, ld) && ld.get(tag("TNAM"), txst)) {
                const Record *tr = lo.winner(lo.resolve(lr->plugin, txst));
                RecordData td;
                if (tr && lo.read(*tr, td)) {
                    std::string t0 = td.zstring(tag("TX00")), t1 = td.zstring(tag("TX01"));
                    if (!t0.empty()) p.first = esm::normalize_asset_path(t0, "textures/");
                    if (!t1.empty()) p.second = esm::normalize_asset_path(t1, "textures/");
                }
            } else {
                ltex_missing_txst++;
            }
        }
        return ltex_cache[ltex] = p;
    };
    LtexResolver resolver = [&](u32 ltex) {
        const auto &p = ltex_paths(ltex);
        out.textures.insert(p.first);
        if (!p.second.empty()) out.textures.insert(p.second);
        return p.first;
    };

    // ---- terrain + cells ---------------------------------------------------------------------
    std::map<std::pair<int, int>, std::vector<RefOut *>> refs_by_cell;
    for (auto &ro : refs) refs_by_cell[{ro.gx, ro.gy}].push_back(&ro);
    std::map<std::pair<int, int>, std::vector<f32>> heights;  // for the euler check
    std::vector<OskWorldCellEntry> index;
    std::map<std::string, int> base_type_hist, unknown_hist, nomodel_hist;
    int no_model_total = 0, unknown_total = 0, marker_total = 0, light_total = 0, estimated_total = 0;
    int dropped_hist[16] = {}, layer_hist[8] = {};
    f32 hmin = FLT_MAX, hmax = -FLT_MAX;
    out.refs_csv = "form_id,base_form_id,base_type,base_edid,cell_x,cell_y,flags,model,pos_x,pos_y,pos_z,rot_x,rot_y,rot_z,scale\n";

    for (int gy = opt.min_y; gy <= opt.max_y; gy++) {
        for (int gx = opt.min_x; gx <= opt.max_x; gx++) {
            auto cit = cells.find({gx, gy});
            auto &rlist = refs_by_cell[{gx, gy}];
            if (cit == cells.end() && rlist.empty()) continue;
            CellInfo ci;
            if (cit != cells.end()) ci = cit->second;
            CellStats cs;
            cs.gx = gx;
            cs.gy = gy;
            cs.form_id = ci.form_id;
            cs.editor_id = ci.edid;
            cs.name = ci.name;
            OskCellHeader ch{};
            ch.magic = OSK_CELL_MAGIC;
            ch.version = OSK_WORLD_VERSION;
            ch.flags = OSK_CELLF_EXTERIOR;
            ch.form_id = ci.form_id;
            ch.world_form_id = W;
            ch.grid_x = (s16)gx;
            ch.grid_y = (s16)gy;
            ch.water_height = ci.has_water_height ? ci.water : default_water;
            if (ci.data_flags & 0x2) ch.flags |= OSK_CELLF_HAS_WATER;
            std::memcpy(ch.ambient, ci.ambient, 4);
            std::memcpy(ch.directional, ci.directional, 4);
            std::memcpy(ch.fog_near_color, ci.fog_near, 4);
            std::memcpy(ch.fog_far_color, ci.fog_far, 4);
            ch.fog_near = ci.fog_near_d;
            ch.fog_far = ci.fog_far_d;
            ch.lighting_template = ci.ltmp;
            std::snprintf(ch.editor_id, sizeof ch.editor_id, "%s", ci.edid.c_str());
            cs.water = ch.water_height;
            f32 bmin[3] = {gx * OSK_CELL_SIZE, gy * OSK_CELL_SIZE, FLT_MAX};
            f32 bmax[3] = {(gx + 1) * OSK_CELL_SIZE, (gy + 1) * OSK_CELL_SIZE, -FLT_MAX};

            // terrain
            if (ci.land) {
                RecordData ld;
                LandData land;
                if (lo.read(*ci.land, ld, err) && parse_land(lo, *ci.land, ld, land, err)) {
                    std::vector<u8> tp;
                    TerrainBuildStats ts;
                    build_terrain_payload(land, W, gx, gy, default_land, resolver, tp, ts);
                    Payload p;
                    p.key = osk_synth_key(OSK_ASSET_TERRAIN, W, (u32)(s32)gx, (u32)(s32)gy);
                    p.type = OSK_ASSET_TERRAIN;
                    p.bytes = std::move(tp);
                    char nm[96];
                    std::snprintf(nm, sizeof nm, "terrain:%s:%d,%d", world_edid.c_str(), gx, gy);
                    p.name = nm;
                    ch.terrain_key = p.key;
                    ch.flags |= OSK_CELLF_HAS_TERRAIN;
                    out.payloads.push_back(std::move(p));
                    cs.terrain = true;
                    cs.tz_min = ts.z_min;
                    cs.tz_max = ts.z_max;
                    bmin[2] = std::min(bmin[2], ts.z_min);
                    bmax[2] = std::max(bmax[2], ts.z_max);
                    hmin = std::min(hmin, ts.z_min);
                    hmax = std::max(hmax, ts.z_max);
                    for (int q = 0; q < 4; q++) {
                        cs.layers[q] = ts.layer_count[q];
                        cs.dropped[q] = ts.dropped_layers[q];
                        dropped_hist[std::min(15, ts.dropped_layers[q])]++;
                        layer_hist[std::min(7, ts.layer_count[q])]++;
                    }
                    std::vector<f32> hv(land.heights, land.heights + kLandGrid * kLandGrid);
                    if (!land.has_heights) std::fill(hv.begin(), hv.end(), default_land);
                    heights[{gx, gy}] = std::move(hv);
                }
            }

            // refs
            std::sort(rlist.begin(), rlist.end(), [](const RefOut *a, const RefOut *b) { return a->r.form_id < b->r.form_id; });
            std::vector<std::string> mesh_paths;
            std::vector<OskCellRef> crefs;
            std::vector<OskCellLight> clights;
            for (RefOut *ro : rlist) {
                const BaseInfo &b = *ro->base;
                base_type_hist[esm::tag_str(b.type ? b.type : tag("????"))]++;
                cs.refs++;
                if (ro->r.flags & OSK_REFF_DISABLED) cs.disabled++;
                if (ro->r.flags & OSK_REFF_PERSISTENT) cs.persistent++;
                if (ro->has_light) { clights.push_back(ro->light); cs.lights++; light_total++; }
                bool marker = (ro->r.flags & OSK_REFF_MARKER) != 0;
                if (marker) { cs.markers++; marker_total++; }
                else if (b.kind == BK_UNKNOWN) {
                    cs.unknown_base++; unknown_total++;
                    unknown_hist[b.type ? esm::tag_str(b.type) : "<missing base>"]++;
                } else if (b.kind == BK_NOMODEL_SKIP) { cs.no_model++; no_model_total++; nomodel_hist[esm::tag_str(b.type)]++; }
                OskCellRef cr = ro->r;
                bool renderable = !marker && b.kind == BK_RENDER;
                if (renderable) {
                    auto it = std::find(mesh_paths.begin(), mesh_paths.end(), b.model);
                    if (it == mesh_paths.end()) { mesh_paths.push_back(b.model); it = mesh_paths.end() - 1; }
                    cr.mesh_index = (u16)(it - mesh_paths.begin());
                    out.meshes.insert(b.model);
                    cs.rendered++;
                }
                // bounding sphere
                f32 sp[4];
                if (renderable && bounds.loaded() && bounds.sphere(osk_path_key(b.model.c_str()), sp)) {
                    f32 c[3];
                    xform_point(cr.world, sp, c);
                    cr.sphere[0] = c[0]; cr.sphere[1] = c[1]; cr.sphere[2] = c[2];
                    cr.sphere[3] = sp[3] * std::fabs(cr.scale);
                } else {
                    cr.sphere[0] = cr.pos[0]; cr.sphere[1] = cr.pos[1]; cr.sphere[2] = cr.pos[2];
                    cr.sphere[3] = renderable ? opt.placeholder_radius * std::fabs(cr.scale) : 0.f;
                    if (renderable) { cr.flags |= OSK_REFF_SPHERE_ESTIMATED_B2; estimated_total++; }
                }
                if (renderable) {
                    for (int k = 0; k < 3; k++) {
                        bmin[k] = std::min(bmin[k], cr.sphere[k] - cr.sphere[3]);
                        bmax[k] = std::max(bmax[k], cr.sphere[k] + cr.sphere[3]);
                    }
                }
                crefs.push_back(cr);
                appendf(out.refs_csv, "0x%08X,0x%08X,%s,%s,%d,%d,0x%04X,%s,%.3f,%.3f,%.3f,%.6f,%.6f,%.6f,%.4f\n", cr.form_id,
                        cr.base_form_id, b.type ? esm::tag_str(b.type).c_str() : "", b.edid.c_str(), gx, gy, cr.flags,
                        renderable ? b.model.c_str() : "", cr.pos[0], cr.pos[1], cr.pos[2], cr.rot[0], cr.rot[1],
                        cr.rot[2], cr.scale);
            }
            if (bmin[2] > bmax[2]) { bmin[2] = ch.water_height; bmax[2] = ch.water_height; }
            std::memcpy(ch.bounds_min, bmin, 12);
            std::memcpy(ch.bounds_max, bmax, 12);
            cs.z_min = bmin[2];
            cs.z_max = bmax[2];
            cs.meshes = (int)mesh_paths.size();

            // serialise cell payload
            size_t off = align_up(sizeof(OskCellHeader), 16);
            ch.ref_count = (u32)crefs.size();
            ch.ref_offset = (u32)off;
            off += crefs.size() * sizeof(OskCellRef);
            off = align_up(off, 16);
            ch.mesh_count = (u32)mesh_paths.size();
            ch.mesh_offset = (u32)off;
            off += mesh_paths.size() * 8;
            off = align_up(off, 16);
            ch.light_count = (u32)clights.size();
            ch.light_offset = (u32)off;
            off += clights.size() * sizeof(OskCellLight);
            Payload p;
            p.bytes.assign(align_up(off, 16), 0);
            std::memcpy(p.bytes.data(), &ch, sizeof ch);
            if (!crefs.empty()) std::memcpy(p.bytes.data() + ch.ref_offset, crefs.data(), crefs.size() * sizeof(OskCellRef));
            for (size_t i = 0; i < mesh_paths.size(); i++) {
                u64 k = osk_path_key(mesh_paths[i].c_str());
                std::memcpy(p.bytes.data() + ch.mesh_offset + i * 8, &k, 8);
            }
            if (!clights.empty()) std::memcpy(p.bytes.data() + ch.light_offset, clights.data(), clights.size() * sizeof(OskCellLight));
            p.key = osk_synth_key(OSK_ASSET_CELL, W, (u32)(s32)gx, (u32)(s32)gy);
            p.type = OSK_ASSET_CELL;
            char nm[96];
            std::snprintf(nm, sizeof nm, "cell:%s:%d,%d", world_edid.c_str(), gx, gy);
            p.name = nm;
            out.payloads.push_back(std::move(p));

            OskWorldCellEntry ce{};
            ce.grid_x = (s16)gx;
            ce.grid_y = (s16)gy;
            ce.flags = ch.flags;
            ce.ref_count = (u16)std::min(cs.rendered, 65535);
            ce.z_min = bmin[2];
            ce.z_max = bmax[2];
            index.push_back(ce);
            out.total_refs += cs.refs;
            out.total_rendered += cs.rendered;
            out.cells.push_back(cs);
        }
    }

    // ---- LOD index ------------------------------------------------------------------------------
    std::vector<OskWorldLodEntry> lods;
    int lod_total[2][4] = {};
    int tree_lod_blocks = 0;
    {
        const std::string wl = lower(world_edid);
        const std::string pre_t = "meshes/terrain/" + wl + "/" + wl + ".";
        const std::string pre_o = "meshes/terrain/" + wl + "/objects/" + wl + ".";
        const std::string pre_tree = "meshes/terrain/" + wl + "/trees/";
        std::set<std::string> seen;
        std::set<std::string> have_archive(opt.archive_files.begin(), opt.archive_files.end());
        for (const auto &f : opt.archive_files) {
            int kind;
            const char *rest;
            if (f.compare(0, pre_o.size(), pre_o) == 0) { kind = 1; rest = f.c_str() + pre_o.size(); }
            else if (f.compare(0, pre_t.size(), pre_t) == 0) { kind = 0; rest = f.c_str() + pre_t.size(); }
            else continue;
            int L, x, y;
            char ext[8] = {};
            if (std::sscanf(rest, "%d.%d.%d.%3s", &L, &x, &y, ext) != 4) continue;
            if ((kind == 0 && std::strcmp(ext, "btr") != 0) || (kind == 1 && std::strcmp(ext, "bto") != 0)) continue;
            int li = L == 4 ? 0 : L == 8 ? 1 : L == 16 ? 2 : L == 32 ? 3 : -1;
            if (li < 0 || !seen.insert(f).second) continue;
            lod_total[kind][li]++;
            int m = opt.lod_margin[li];
            if (x + L - 1 < opt.min_x - m || x > opt.max_x + m || y + L - 1 < opt.min_y - m || y > opt.max_y + m) continue;
            OskWorldLodEntry e{};
            e.grid_x = (s16)x;
            e.grid_y = (s16)y;
            e.level = (u8)L;
            e.kind = (u8)kind;
            e.mesh_key = osk_path_key(f.c_str());
            lods.push_back(e);
            out.meshes.insert(f);
            // LOD textures referenced by the block meshes (B1 also discovers them from the NIFs; listing them here
            // keeps textures_needed.txt complete): terrain blocks have per-block diffuse + normal, object blocks share
            // one atlas per world.
            if (kind == 0) {
                char t[160];
                std::snprintf(t, sizeof t, "textures/terrain/%s/%s.%d.%d.%d", wl.c_str(), wl.c_str(), L, x, y);
                for (const char *suf : {".dds", "_n.dds"}) {
                    std::string tp = std::string(t) + suf;
                    if (have_archive.count(tp)) out.textures.insert(tp);
                }
            } else {
                for (const char *suf : {".objects.dds", ".objects_n.dds"}) {
                    std::string tp = "textures/terrain/" + wl + "/objects/" + wl + suf;
                    if (have_archive.count(tp)) out.textures.insert(tp);
                }
            }
        }
        for (const auto &f : opt.archive_files)
            if (f.compare(0, pre_tree.size(), pre_tree) == 0) tree_lod_blocks++;
        std::sort(lods.begin(), lods.end(), [](const OskWorldLodEntry &a, const OskWorldLodEntry &b) {
            if (a.kind != b.kind) return a.kind < b.kind;
            if (a.level != b.level) return a.level < b.level;
            if (a.grid_y != b.grid_y) return a.grid_y < b.grid_y;
            return a.grid_x < b.grid_x;
        });
        out.lod_entries = (int)lods.size();
    }

    // ---- world index payload ----------------------------------------------------------------------
    {
        std::sort(index.begin(), index.end(), [](const OskWorldCellEntry &a, const OskWorldCellEntry &b) {
            return a.grid_y != b.grid_y ? a.grid_y < b.grid_y : a.grid_x < b.grid_x;
        });
        OskWorldHeader wh{};
        wh.magic = OSK_WORLD_MAGIC;
        wh.version = OSK_WORLD_VERSION;
        wh.world_form_id = W;
        std::snprintf(wh.editor_id, sizeof wh.editor_id, "%s", world_edid.c_str());
        wh.min_x = (s16)opt.min_x; wh.min_y = (s16)opt.min_y; wh.max_x = (s16)opt.max_x; wh.max_y = (s16)opt.max_y;
        wh.default_water_height = default_water;
        wh.default_land_height = default_land;
        size_t off = align_up(sizeof wh, 16);
        wh.cell_count = (u32)index.size();
        wh.cell_offset = (u32)off;
        off = align_up(off + index.size() * sizeof(OskWorldCellEntry), 16);
        wh.lod_count = (u32)lods.size();
        wh.lod_offset = (u32)off;
        off += lods.size() * sizeof(OskWorldLodEntry);
        Payload p;
        p.bytes.assign(align_up(off, 16), 0);
        std::memcpy(p.bytes.data(), &wh, sizeof wh);
        if (!index.empty()) std::memcpy(p.bytes.data() + wh.cell_offset, index.data(), index.size() * sizeof(OskWorldCellEntry));
        if (!lods.empty()) std::memcpy(p.bytes.data() + wh.lod_offset, lods.data(), lods.size() * sizeof(OskWorldLodEntry));
        p.key = osk_synth_key(OSK_ASSET_WORLD, W, 0, 0);
        p.type = OSK_ASSET_WORLD;
        p.name = "world:" + world_edid;
        out.payloads.push_back(std::move(p));
    }

    // ---- Euler convention check (roads should follow the terrain normal) ------------------------
    std::string euler;
    if (opt.euler_check) {
        auto terrain_normal = [&](f32 x, f32 y, f32 n[3]) -> bool {
            int gx = grid_of(x), gy = grid_of(y);
            auto it = heights.find({gx, gy});
            if (it == heights.end()) return false;
            const auto &h = it->second;
            int cx = (int)std::lround((x - (f32)gx * OSK_CELL_SIZE) / 128.f), cy = (int)std::lround((y - (f32)gy * OSK_CELL_SIZE) / 128.f);
            cx = std::max(1, std::min(31, cx));
            cy = std::max(1, std::min(31, cy));
            f32 dx = (h[cy * 33 + cx + 1] - h[cy * 33 + cx - 1]) / 256.f;
            f32 dy = (h[(cy + 1) * 33 + cx] - h[(cy - 1) * 33 + cx]) / 256.f;
            f32 l = std::sqrt(dx * dx + dy * dy + 1.f);
            n[0] = -dx / l; n[1] = -dy / l; n[2] = 1.f / l;
            return true;
        };
        int count = 0, a_better = 0, b_better = 0, a_within = 0, b_within = 0;
        double a_sum = 0, b_sum = 0;
        for (const auto &ro : refs) {
            if (!ro.base || ro.base->model.find("/roads/") == std::string::npos) continue;
            if (std::fabs(ro.r.rot[0]) < 0.02f && std::fabs(ro.r.rot[1]) < 0.02f) continue;
            f32 n[3];
            if (!terrain_normal(ro.r.pos[0], ro.r.pos[1], n)) continue;
            f32 s = ro.r.scale != 0 ? ro.r.scale : 1.f;
            f32 ua[3] = {ro.r.world[2] / s, ro.r.world[6] / s, ro.r.world[10] / s};
            f32 mb[9];
            skyrim_ref_matrix_zyx_alt(ro.r.rot, mb);
            f32 ub[3] = {mb[2], mb[5], mb[8]};
            auto ang = [&](const f32 u[3]) {
                double c = u[0] * n[0] + u[1] * n[1] + u[2] * n[2];
                return std::acos(std::max(-1.0, std::min(1.0, c))) * 180.0 / M_PI;
            };
            double ea = ang(ua), eb = ang(ub);
            count++;
            a_sum += ea;
            b_sum += eb;
            if (ea < eb) a_better++; else if (eb < ea) b_better++;
            if (ea < 5) a_within++;
            if (eb < 5) b_within++;
        }
        appendf(euler, "euler check (tilted road refs vs terrain normal): n=%d\n", count);
        if (count) {
            appendf(euler, "  XYZ (R=Rx(-x)Ry(-y)Rz(-z), USED): mean err %.2f deg, <5deg %.1f%%, better in %d\n", a_sum / count,
                    100.0 * a_within / count, a_better);
            appendf(euler, "  ZYX (R=Rz(-z)Ry(-y)Rx(-x), alt) : mean err %.2f deg, <5deg %.1f%%, better in %d\n", b_sum / count,
                    100.0 * b_within / count, b_better);
        }
    }

    // ---- report -----------------------------------------------------------------------------------
    appendf(rep, "\ncells converted: %zu, refs: %d (rendered %d, markers %d, base without model %d, unknown base type %d, "
                 "lights %d), spheres estimated: %d\n",
            out.cells.size(), out.total_refs, out.total_rendered, marker_total, no_model_total, unknown_total, light_total,
            estimated_total);
    appendf(rep, "unique meshes (refs): %zu incl. LOD; textures (terrain layers + LOD): %zu; LOD entries in index: %zu\n", out.meshes.size(),
            out.textures.size(), lods.size());
    appendf(rep, "LOD meshes available in archives: btr L4/8/16/32 = %d/%d/%d/%d, bto = %d/%d/%d/%d\n", lod_total[0][0],
            lod_total[0][1], lod_total[0][2], lod_total[0][3], lod_total[1][0], lod_total[1][1], lod_total[1][2],
            lod_total[1][3]);
    appendf(rep, "tree LOD blocks (.btt, not indexed in v1: no OskWorldLodEntry kind): %d\n", tree_lod_blocks);
    if (!opt.archive_files.empty()) {
        std::set<std::string> have(opt.archive_files.begin(), opt.archive_files.end());
        std::vector<std::string> miss_m, miss_t;
        for (const auto &m : out.meshes) if (!have.count(m)) miss_m.push_back(m);
        for (const auto &t : out.textures) if (!have.count(t)) miss_t.push_back(t);
        appendf(rep, "needed paths missing from archives: meshes %zu, textures %zu\n", miss_m.size(), miss_t.size());
        for (size_t i = 0; i < miss_m.size() && i < 25; i++) appendf(rep, "  missing mesh: %s\n", miss_m[i].c_str());
        for (size_t i = 0; i < miss_t.size() && i < 25; i++) appendf(rep, "  missing texture: %s\n", miss_t[i].c_str());
    }
    if (hmin <= hmax) appendf(rep, "terrain height range: %.1f .. %.1f\n", hmin, hmax);
    appendf(rep, "LTEX lookups falling back to default texture (%s): %d; LTEX without TXST: %d\n", opt.default_land_texture.c_str(),
            ltex_default_used, ltex_missing_txst);
    appendf(rep, "quadrant layer counts (incl. base):");
    for (int i = 0; i < 8; i++) if (layer_hist[i]) appendf(rep, " %d:%d", i, layer_hist[i]);
    appendf(rep, "\ndropped layers histogram (per quadrant):");
    for (int i = 0; i < 16; i++) if (dropped_hist[i]) appendf(rep, " %d:%d", i, dropped_hist[i]);
    appendf(rep, "\nbase types of refs:");
    for (const auto &kv : base_type_hist) appendf(rep, " %s:%d", kv.first.c_str(), kv.second);
    appendf(rep, "\nunknown base types:");
    for (const auto &kv : unknown_hist) appendf(rep, " %s:%d", kv.first.c_str(), kv.second);
    appendf(rep, "\nbase types without model (skipped):");
    for (const auto &kv : nomodel_hist) appendf(rep, " %s:%d", kv.first.c_str(), kv.second);
    appendf(rep, "\n\n%s", euler.c_str());
    appendf(rep, "\nmap markers in world (name, grid, pos):\n");
    std::sort(map_markers.begin(), map_markers.end(), [](const MapMarker &a, const MapMarker &b) { return a.name < b.name; });
    for (const auto &m : map_markers)
        appendf(rep, "  %-32s grid (%4d,%4d) pos (%9.1f,%9.1f,%8.1f) form 0x%08X type %u%s\n", m.name.c_str(), m.gx, m.gy,
                m.pos[0], m.pos[1], m.pos[2], m.form_id, m.type, in_region(m.gx, m.gy) ? "  [in region]" : "");
    appendf(rep, "\nper-cell: grid form edid name refs rendered markers nomodel unknown lights disabled persistent meshes "
                 "terrain tz_min tz_max z_min z_max water layers(q0..3) dropped(q0..3)\n");
    for (const auto &c : out.cells)
        appendf(rep, "  (%3d,%3d) 0x%08X %-20s %-16s %4d %4d %3d %3d %3d %3d %3d %3d %3d %d %8.1f %8.1f %8.1f %8.1f %7.1f %d%d%d%d %d%d%d%d\n",
                c.gx, c.gy, c.form_id, c.editor_id.c_str(), c.name.c_str(), c.refs, c.rendered, c.markers, c.no_model,
                c.unknown_base, c.lights, c.disabled, c.persistent, c.meshes, c.terrain ? 1 : 0, c.tz_min, c.tz_max, c.z_min,
                c.z_max, c.water, c.layers[0], c.layers[1], c.layers[2], c.layers[3], c.dropped[0], c.dropped[1],
                c.dropped[2], c.dropped[3]);
    return true;
}

}  // namespace world
}  // namespace osk
