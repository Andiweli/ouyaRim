// osk-occluders: T-O1 occluder table (osk/occluder.h) from converted world + mesh paks.
//
//   osk-occluders --world world_tamriel.osk [--world world_whiterun.osk ...] --meshes meshes.osk --out occluders.osk
//                 [--data <Skyrim Data>] [--plugins Skyrim.esm,Update.esm] [--cells x0,y0,x1,y1] [--jobs N]
//                 [--min-extent 256] [--max-res 40] [--max-boxes 4] [--report out.txt] [--verbose]
//
// Exterior cells only. Frame refs = occluder refs whose occluder geometry is at least --min-extent wide; each gets
// boxes built from its own triangles plus those of overlapping same-cell occluder refs (occluder_build.h). Without
// --data, doors are never occluders (a door may open); with --data (Skyrim install opened READ-ONLY) load doors
// (XTEL) are, and refs with an enable parent (XESP) or a script (VMAD on ref or base) and bases other than STAT / load
// DOOR are vetoed. Rebuild whenever meshes.osk or a world pak changes (the runtime checks cell payload sizes and ref
// form ids and ignores stale cells). The output is written to <out>.tmp and renamed into place when complete.
#include "plugin_list.h"
#include "esm_reader.h"
#include "occluder_build.h"
#include "pak_read.h"

#include <common/pak_writer.h>
#include <osk/hash.h>
#include <osk/mesh.h>
#include <osk/occluder.h>
#include <osk/pak.h>
#include <osk/world.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

using namespace osk;
using occb::V3;

static void usage() {
    std::fprintf(stderr,
                 "usage: osk-occluders --world in.osk [--world ...] --meshes meshes.osk --out occluders.osk\n"
                 "                     [--data <Skyrim Data>] [--plugins Skyrim.esm,Update.esm] [--cells x0,y0,x1,y1]\n"
                 "                     [--jobs N] [--min-extent U] [--max-res N] [--max-boxes N] [--report file] [--verbose]\n");
}

namespace {

struct MeshGeo { // per mesh key: occluder triangle AABB in object space
    bool ok = false;
    u32 tris = 0;
    std::vector<float> lod_err; // OskMeshLodTable.error[] (object units), empty without LODs
    V3 mn{1e30f, 1e30f, 1e30f}, mx{-1e30f, -1e30f, -1e30f};
};

struct CellIn {
    std::vector<u8> payload;
    const OskCellHeader *h = nullptr;
    const OskCellRef *refs = nullptr;
    const u64 *mesh_keys = nullptr;
    std::vector<u16> occ;          // occluder ref indices
    std::vector<float> wmn, wmx;   // world AABB of each occluder ref's occluder geometry (3 per occ entry)
};

struct Job {
    u32 cell;      // index into cells
    u32 occ_i;     // index into CellIn::occ (the frame ref)
    std::vector<occb::Box> boxes;
    occb::Info info;
    double secs = 0;
};

static void xform_aabb(const float *W, V3 mn, V3 mx, float *omn, float *omx) {
    for (int r = 0; r < 3; r++) {
        float c = W[r * 4 + 3], lo = c, hi = c;
        const float a[3] = {mn.x, mn.y, mn.z}, b[3] = {mx.x, mx.y, mx.z};
        for (int k = 0; k < 3; k++) {
            float e = W[r * 4 + k] * a[k], f = W[r * 4 + k] * b[k];
            lo += std::min(e, f), hi += std::max(e, f);
        }
        omn[r] = lo, omx[r] = hi;
    }
}

// inverse of a row-major 3x4 affine matrix
static bool inverse34(const float *m, float *o) {
    float a = m[0], b = m[1], c = m[2], d = m[4], e = m[5], f = m[6], g = m[8], h = m[9], i = m[10];
    float A = e * i - f * h, B = -(d * i - f * g), C = d * h - e * g;
    float det = a * A + b * B + c * C;
    if (std::fabs(det) < 1e-12f) return false;
    float id = 1.f / det;
    float r[9] = {A * id, -(b * i - c * h) * id, (b * f - c * e) * id, B * id, (a * i - c * g) * id, -(a * f - c * d) * id,
                  C * id, -(a * h - b * g) * id, (a * e - b * d) * id};
    for (int k = 0; k < 3; k++) {
        o[k * 4 + 0] = r[k * 3 + 0], o[k * 4 + 1] = r[k * 3 + 1], o[k * 4 + 2] = r[k * 3 + 2];
        o[k * 4 + 3] = -(r[k * 3 + 0] * m[3] + r[k * 3 + 1] * m[7] + r[k * 3 + 2] * m[11]);
    }
    return true;
}

static void mul34(const float *a, const float *b, float *o) { // o = a * b (affine)
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 3; c++) o[r * 4 + c] = a[r * 4] * b[c] + a[r * 4 + 1] * b[4 + c] + a[r * 4 + 2] * b[8 + c];
        o[r * 4 + 3] = a[r * 4] * b[3] + a[r * 4 + 1] * b[7] + a[r * 4 + 2] * b[11] + a[r * 4 + 3];
    }
}

} // namespace

int main(int argc, char **argv) {
    std::vector<std::string> worlds;
    std::string meshes_path, out, data_dir, report, plugins = "Skyrim.esm,Update.esm";
    int cx0 = -32768, cy0 = -32768, cx1 = 32767, cy1 = 32767;
    int jobs_n = (int)std::max(1u, std::thread::hardware_concurrency());
    bool verbose = false;
    occb::Params prm;
    occb::default_params(&prm);
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        auto next = [&]() -> const char * {
            if (i + 1 >= argc) { usage(); std::exit(2); }
            return argv[++i];
        };
        if (a == "--world") worlds.push_back(next());
        else if (a == "--meshes") meshes_path = next();
        else if (a == "--out") out = next();
        else if (a == "--data") data_dir = next();
        else if (a == "--plugins") plugins = next();
        else if (a == "--cells") {
            if (std::sscanf(next(), "%d,%d,%d,%d", &cx0, &cy0, &cx1, &cy1) != 4) { usage(); return 2; }
        } else if (a == "--jobs") jobs_n = std::max(1, std::atoi(next()));
        else if (a == "--min-extent") prm.min_extent = (float)std::atof(next());
        else if (a == "--max-res") prm.max_res = (u32)std::atoi(next());
        else if (a == "--max-boxes") prm.max_boxes = (u32)std::atoi(next());
        else if (a == "--report") report = next();
        else if (a == "--verbose") verbose = true;
        else if (a == "-h" || a == "--help") { usage(); return 0; }
        else { std::fprintf(stderr, "unknown arg %s\n", a.c_str()); usage(); return 2; }
    }
    if (worlds.empty() || meshes_path.empty() || out.empty()) { usage(); return 2; }
    auto t0 = std::chrono::steady_clock::now();
    auto secs = [&]() { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); };
    std::string err;

    oska::PakReader meshes;
    if (!meshes.open(meshes_path, &err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }

    esm::LoadOrder lo;
    bool have_esm = false;
    if (!data_dir.empty()) {
        size_t p = 0;
        bool ok = true;
        plugins = osk::esm::resolve_plugins_or_die(data_dir, plugins);  // auto / @plugins.txt / masters first
        while (p <= plugins.size() && ok) {
            size_t c = plugins.find(',', p);
            if (c == std::string::npos) c = plugins.size();
            std::string n = plugins.substr(p, c - p);
            p = c + 1;
            if (!n.empty()) ok = lo.add_file(data_dir + "/" + n, &err);
        }
        if (ok) ok = lo.build(&err);
        if (!ok) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
        have_esm = true;
    }
    std::map<std::string, int> veto;
    std::unordered_map<u32, int> base_kind; // 0 = vetoed, 1 = STAT, 2 = DOOR
    auto esm_ok = [&](const OskCellRef &r) -> bool {
        const esm::Record *rr = lo.winner(r.form_id);
        if (!rr) { veto["ref not in ESM"]++; return false; }
        esm::RecordData d;
        if (!lo.read(*rr, d)) { veto["ref unreadable"]++; return false; }
        if (d.find(esm::tag("XESP"))) { veto["enable parent (XESP)"]++; return false; }
        if (d.find(esm::tag("VMAD"))) { veto["ref script (VMAD)"]++; return false; }
        auto bit = base_kind.find(r.base_form_id);
        if (bit == base_kind.end()) {
            int k = 0;
            const esm::Record *br = lo.winner(r.base_form_id);
            esm::RecordData bd;
            if (br && lo.read(*br, bd) && !bd.find(esm::tag("VMAD"))) {
                if (br->type == esm::tag("STAT")) k = 1;
                else if (br->type == esm::tag("DOOR")) k = 2;
            }
            bit = base_kind.emplace(r.base_form_id, k).first;
        }
        if (!bit->second) { veto["base type / script"]++; return false; }
        if (bit->second == 2 && !d.find(esm::tag("XTEL"))) { veto["door without XTEL (may open)"]++; return false; }
        return true;
    };

    // ---- cells + occluder refs
    std::vector<CellIn> cells;
    std::unordered_map<u64, std::vector<u8>> mesh_bytes;
    std::unordered_map<u64, MeshGeo> mesh_geo;
    auto geo = [&](u64 key) -> const MeshGeo * {
        auto it = mesh_geo.find(key);
        if (it != mesh_geo.end()) return it->second.ok ? &it->second : nullptr;
        MeshGeo g;
        std::vector<u8> b;
        if (meshes.read(key, b) && occb::mesh_ok(b.data(), b.size())) {
            std::vector<occb::Tri> tris;
            const float I[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
            g.tris = occb::add_mesh(b.data(), b.size(), I, 0, nullptr, nullptr, tris, &g.mn, &g.mx);
            g.ok = g.tris > 0;
            const OskMeshHeader *mh = (const OskMeshHeader *)b.data();
            u32 to = mh->reserved[0];
            if ((mh->flags & OSK_MESH_F_LODS) && to && !(to & 15u) && (u64)to + sizeof(OskMeshLodTable) <= b.size()) {
                const OskMeshLodTable *t = (const OskMeshLodTable *)(b.data() + to);
                if (t->magic == OSK_MESH_LOD_MAGIC && t->level_count && t->level_count <= OSK_MESH_MAX_LODS)
                    g.lod_err.assign(t->error, t->error + t->level_count);
            }
            if (g.ok) mesh_bytes[key] = std::move(b);
        }
        auto &slot = mesh_geo[key];
        slot = g;
        return slot.ok ? &slot : nullptr;
    };
    u32 cells_ext = 0, refs_total = 0, refs_occ = 0;
    std::map<std::string, int> skipped;
    const u16 bad_flags = OSK_REFF_MARKER | OSK_REFF_FLORA | OSK_REFF_LIGHT | OSK_REFF_ACTIVATOR | OSK_REFF_CONTAINER |
                          OSK_REFF_DISABLED | OSK_REFF_ENABLE_PARENT | OSK_REFF_BATCHED;
    for (const auto &wp : worlds) {
        oska::PakReader world;
        if (!world.open(wp, &err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
        for (const auto &e : world.entries()) {
            if (e.type != OSK_ASSET_CELL) continue;
            CellIn c;
            if (!world.read(e.key, c.payload, &err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
            if (c.payload.size() < sizeof(OskCellHeader)) continue;
            c.h = (const OskCellHeader *)c.payload.data();
            if (c.h->magic != OSK_CELL_MAGIC || !(c.h->flags & OSK_CELLF_EXTERIOR)) continue;
            if (c.h->grid_x < cx0 || c.h->grid_x > cx1 || c.h->grid_y < cy0 || c.h->grid_y > cy1) continue;
            if ((u64)c.h->ref_offset + (u64)c.h->ref_count * sizeof(OskCellRef) > c.payload.size() ||
                (u64)c.h->mesh_offset + (u64)c.h->mesh_count * 8 > c.payload.size() || c.h->ref_count > 0xFFFF) {
                std::fprintf(stderr, "warning: cell %08X: bad tables, skipped\n", c.h->form_id);
                continue;
            }
            cells_ext++;
            c.refs = (const OskCellRef *)(c.payload.data() + c.h->ref_offset);
            c.mesh_keys = (const u64 *)(c.payload.data() + c.h->mesh_offset);
            for (u32 r = 0; r < c.h->ref_count; r++) {
                const OskCellRef &ref = c.refs[r];
                if (ref.mesh_index == 0xFFFF || ref.mesh_index >= c.h->mesh_count) continue;
                refs_total++;
                if (ref.flags & bad_flags) { skipped["ref flags"]++; continue; }
                if ((ref.flags & OSK_REFF_DOOR) && !have_esm) { skipped["door (no --data)"]++; continue; }
                if (have_esm && !esm_ok(ref)) continue;
                const MeshGeo *g = geo(c.mesh_keys[ref.mesh_index]);
                if (!g) { skipped["no occluder triangles"]++; continue; }
                float mn[3], mx[3];
                xform_aabb(ref.world, g->mn, g->mx, mn, mx);
                c.occ.push_back((u16)r);
                c.wmn.insert(c.wmn.end(), mn, mn + 3);
                c.wmx.insert(c.wmx.end(), mx, mx + 3);
                refs_occ++;
            }
            if (!c.occ.empty()) cells.push_back(std::move(c));
        }
    }
    // frame refs: occluder geometry at least min_extent wide (object units x ref scale)
    std::vector<Job> jobs;
    for (u32 ci = 0; ci < cells.size(); ci++) {
        const CellIn &c = cells[ci];
        for (u32 k = 0; k < c.occ.size(); k++) {
            const MeshGeo &g = mesh_geo[c.mesh_keys[c.refs[c.occ[k]].mesh_index]];
            float ext = std::max(g.mx.x - g.mn.x, std::max(g.mx.y - g.mn.y, g.mx.z - g.mn.z));
            if (ext * c.refs[c.occ[k]].scale < prm.min_extent) continue;
            Job j;
            j.cell = ci, j.occ_i = k;
            jobs.push_back(std::move(j));
        }
    }
    std::printf("osk-occluders: %u exterior cells, %u refs with mesh, %u occluder refs, %zu frame refs (%.1fs)\n", cells_ext,
                refs_total, refs_occ, jobs.size(), secs());
    std::fflush(stdout);

    // ---- build (parallel over frame refs; everything read below is immutable)
    std::atomic<u32> next_job{0}, done{0};
    std::mutex print_mu;
    auto worker = [&]() {
        std::vector<occb::Tri> tris;
        for (;;) {
            u32 ji = next_job.fetch_add(1);
            if (ji >= jobs.size()) break;
            auto tj = std::chrono::steady_clock::now();
            Job &j = jobs[ji];
            const CellIn &c = cells[j.cell];
            const OskCellRef &F = c.refs[c.occ[j.occ_i]];
            const MeshGeo &fg = mesh_geo.at(c.mesh_keys[F.mesh_index]);
            float inv[12];
            if (!inverse34(F.world, inv)) { j.info.skip = "singular"; continue; }
            tris.clear();
            const float I[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
            const auto &fb = mesh_bytes.at(c.mesh_keys[F.mesh_index]);
            occb::add_mesh(fb.data(), fb.size(), I, 0, nullptr, nullptr, tris, nullptr, nullptr);
            // neighbours overlapping the frame ref's world AABB grown by a margin (grid padding + slack)
            float ext = std::max(fg.mx.x - fg.mn.x, std::max(fg.mx.y - fg.mn.y, fg.mx.z - fg.mn.z));
            float pad = std::max(ext / (float)prm.max_res, prm.min_voxel) * 2.f;
            V3 cmn = {fg.mn.x - pad, fg.mn.y - pad, fg.mn.z - pad}, cmx = {fg.mx.x + pad, fg.mx.y + pad, fg.mx.z + pad};
            const float *fmn = &c.wmn[j.occ_i * 3], *fmx = &c.wmx[j.occ_i * 3];
            float wpad = pad * F.scale;
            std::vector<u16> ids = {c.occ[j.occ_i]};
            for (u32 k = 0; k < c.occ.size(); k++) {
                if (k == j.occ_i) continue;
                const float *nmn = &c.wmn[k * 3], *nmx = &c.wmx[k * 3];
                bool hit = true;
                for (int a = 0; a < 3; a++) hit = hit && nmn[a] <= fmx[a] + wpad && nmx[a] >= fmn[a] - wpad;
                if (!hit || ids.size() >= 0xFFFF) continue;
                const OskCellRef &N = c.refs[c.occ[k]];
                float M[12];
                mul34(inv, N.world, M);
                const auto &nb = mesh_bytes.at(c.mesh_keys[N.mesh_index]);
                if (occb::add_mesh(nb.data(), nb.size(), M, (u16)ids.size(), &cmn, &cmx, tris, nullptr, nullptr))
                    ids.push_back(c.occ[k]);
            }
            occb::build(tris, fg.mn, fg.mx, (u32)ids.size(), &prm, j.boxes, &j.info);
            for (auto &b : j.boxes) { // local ids -> cell ref indices, frame ref always listed
                std::vector<u16> cr = {ids[0]};
                for (u16 l : b.contrib)
                    if (l) cr.push_back(ids[l]);
                std::sort(cr.begin(), cr.end());
                cr.erase(std::unique(cr.begin(), cr.end()), cr.end());
                b.contrib = cr;
            }
            j.secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - tj).count();
            u32 d = ++done;
            std::lock_guard<std::mutex> lk(print_mu);
            if (verbose)
                std::printf("cell %08X (%d,%d) ref %08X: %zu boxes, %u tris (%zu refs), grid %ux%ux%u voxel %.1f, cut %d bot %d, "
                            "rejected %u, carved %u, rays %llu, %.2fs%s%s\n",
                            c.h->form_id, c.h->grid_x, c.h->grid_y, F.form_id, j.boxes.size(), j.info.tris, ids.size(),
                            j.info.grid[0], j.info.grid[1], j.info.grid[2], (double)j.info.voxel, j.info.cut_layer,
                            j.info.bottom_layer, j.info.rejected, j.info.carved, (unsigned long long)j.info.rays, j.secs,
                            j.info.skip ? ", skip " : "", j.info.skip ? j.info.skip : "");
            else if (d % 200 == 0)
                std::printf("  %u / %zu frame refs (%.1fs)\n", d, jobs.size(), secs());
            std::fflush(stdout);
        }
    };
    std::vector<std::thread> th;
    for (int t = 0; t < jobs_n; t++) th.emplace_back(worker);
    for (auto &t : th) t.join();

    // ---- assemble
    std::vector<OskOccluderCell> ocells;
    std::vector<OskOccluderBox> oboxes;
    std::vector<OskOccluderContrib> contrib;
    auto col_scale = [](const float *w) {
        float s2 = 0.f;
        for (int k = 0; k < 3; k++) s2 = std::max(s2, w[k] * w[k] + w[4 + k] * w[4 + k] + w[8 + k] * w[8 + k]);
        return std::sqrt(s2);
    };
    std::vector<u32> order(cells.size());
    for (u32 i = 0; i < order.size(); i++) order[i] = i;
    std::sort(order.begin(), order.end(), [&](u32 a, u32 b) { return cells[a].h->form_id < cells[b].h->form_id; });
    std::vector<std::vector<u32>> cell_jobs(cells.size());
    for (u32 ji = 0; ji < jobs.size(); ji++) cell_jobs[jobs[ji].cell].push_back(ji);
    u64 rays = 0;
    u32 frames_with_boxes = 0, contrib_multi = 0;
    double build_secs = 0;
    std::map<std::string, int> skips;
    for (u32 ci : order) {
        const CellIn &c = cells[ci];
        OskOccluderCell oc;
        std::memset(&oc, 0, sizeof oc);
        oc.cell_form_id = c.h->form_id;
        oc.cell_src_size = (u32)c.payload.size();
        oc.ref_count = c.h->ref_count;
        oc.first_box = (u32)oboxes.size();
        for (u32 ji : cell_jobs[ci]) {
            const Job &j = jobs[ji];
            rays += j.info.rays;
            build_secs += j.secs;
            if (j.info.skip) skips[j.info.skip]++;
            frames_with_boxes += !j.boxes.empty();
            const OskCellRef &F = c.refs[c.occ[j.occ_i]];
            for (const auto &b : j.boxes) {
                OskOccluderBox o;
                std::memset(&o, 0, sizeof o);
                o.ref_form_id = F.form_id;
                o.ref_index = c.occ[j.occ_i];
                o.contrib_count = (u16)b.contrib.size();
                o.contrib_first = (u32)contrib.size();
                float inset_w = b.inset * col_scale(F.world);
                for (u16 ri : b.contrib) {
                    OskOccluderContrib e;
                    std::memset(&e, 0, sizeof e);
                    e.ref_index = ri;
                    e.lod_err = 3.4e38f;
                    const OskCellRef &R = c.refs[ri];
                    float sc = col_scale(R.world);
                    for (float le : mesh_geo.at(c.mesh_keys[R.mesh_index]).lod_err)
                        if (le * sc > inset_w) { e.lod_err = le * sc; break; } // error[] is non-decreasing
                    contrib.push_back(e);
                }
                contrib_multi += b.contrib.size() > 1;
                for (int k = 0; k < 3; k++) {
                    o.min[k] = b.min[k], o.max[k] = b.max[k];
                    o.keep_min[k] = b.keep_min[k], o.keep_max[k] = b.keep_max[k];
                }
                o.cam_z_min = b.cam_z_min;
                o.cam_z_max = b.cam_z_max;
                o.inset = b.inset;
                oboxes.push_back(o);
            }
        }
        oc.box_count = (u32)oboxes.size() - oc.first_box;
        if (oc.box_count) ocells.push_back(oc);
    }
    OskOccluderHeader hd;
    std::memset(&hd, 0, sizeof hd);
    hd.magic = OSK_OCCLUDER_MAGIC;
    hd.version = OSK_OCCLUDER_VERSION;
    hd.header_size = sizeof hd;
    hd.cell_count = (u32)ocells.size();
    hd.cell_offset = sizeof hd;
    hd.box_count = (u32)oboxes.size();
    hd.box_offset = hd.cell_offset + hd.cell_count * (u32)sizeof(OskOccluderCell);
    hd.box_offset = (hd.box_offset + 15u) & ~15u;
    hd.contrib_count = (u32)contrib.size();
    hd.contrib_offset = hd.box_offset + hd.box_count * (u32)sizeof(OskOccluderBox);
    std::vector<u8> blob(hd.contrib_offset + contrib.size() * sizeof(OskOccluderContrib), 0);
    std::memcpy(blob.data(), &hd, sizeof hd);
    if (!ocells.empty()) std::memcpy(blob.data() + hd.cell_offset, ocells.data(), ocells.size() * sizeof(OskOccluderCell));
    if (!oboxes.empty()) std::memcpy(blob.data() + hd.box_offset, oboxes.data(), oboxes.size() * sizeof(OskOccluderBox));
    if (!contrib.empty())
        std::memcpy(blob.data() + hd.contrib_offset, contrib.data(), contrib.size() * sizeof(OskOccluderContrib));

    const std::string tmp = out + ".tmp";
    PakWriter w;
    if (!w.open(tmp) || !w.add(osk_synth_key(OSK_ASSET_OCCLUDER, 0, 0, 0), OSK_ASSET_OCCLUDER, blob.data(), blob.size(), "occluders") ||
        !w.finish()) {
        std::remove(tmp.c_str());
        std::fprintf(stderr, "error: cannot write %s\n", tmp.c_str());
        return 1;
    }
    if (std::rename(tmp.c_str(), out.c_str()) != 0) { std::fprintf(stderr, "error: rename %s\n", out.c_str()); return 1; }

    char buf[2048];
    std::snprintf(buf, sizeof buf,
                  "osk-occluders -> %s (%.1fs wall, %.1fs build cpu, %d jobs)\n"
                  "params: min_extent %.0f max_res %u min_voxel %.0f max_boxes %u, esm filter %s, cells %d,%d..%d,%d\n"
                  "exterior cells %u, refs with mesh %u, occluder refs %u, frame refs %zu (%u with boxes)\n"
                  "table: %u cells, %u boxes (%u with neighbour contributors), %u contributor entries, %zu bytes, %llu rays\n",
                  out.c_str(), secs(), build_secs, jobs_n, (double)prm.min_extent, prm.max_res, (double)prm.min_voxel,
                  prm.max_boxes, have_esm ? "on" : "off", cx0, cy0, cx1, cy1, cells_ext, refs_total, refs_occ, jobs.size(),
                  frames_with_boxes, hd.cell_count, hd.box_count, contrib_multi, hd.contrib_count, blob.size(),
                  (unsigned long long)rays);
    std::string rep = buf;
    for (const auto &v : skipped) rep += "  ref skipped: " + v.first + " " + std::to_string(v.second) + "\n";
    for (const auto &v : veto) rep += "  esm veto: " + v.first + " " + std::to_string(v.second) + "\n";
    for (const auto &v : skips) rep += "  frame ref without boxes: " + v.first + " " + std::to_string(v.second) + "\n";
    std::fputs(rep.c_str(), stdout);
    if (!report.empty()) {
        if (FILE *f = std::fopen(report.c_str(), "wb")) { std::fputs(rep.c_str(), f); std::fclose(f); }
    }
    return 0;
}
