// osk-pakorder: access-order pak re-layout (T-R2). The OSKP format is unchanged: only payload file offsets move
// (the TOC stays sorted by key, every entry keeps its key, type, flags, sizes and name), so any reader works on the
// output. Streaming on the Vita memory card pays ~3.3 ms per random read (hwcal 0.3.0); assets used together
// sit next to each other after the re-layout, so the IO thread can merge their reads (engine/asset/stream.c).
//
//   osk-pakorder order --data DIR/ [--out ORDER.txt]
//       World first-use order: for each exterior world (world_*.osk; Tamriel first) the LOD blocks (coarse to fine),
//       then its cells along a Hilbert curve over the cell grid; then the interiors (interiors.osk, by form id).
//       Per cell: cell, OSKX side table, terrain, terrain layer textures, then its meshes by largest ref radius
//       (the residency manager requests big, close refs first), each mesh followed by its collision (OSKH) and
//       its material textures. A key is listed at its first use only. Built from world data only (no route
//       traces), so the benchmark routes are an independent test of the order.
//   osk-pakorder apply IN.osk ORDER.txt OUT.osk
//       Rewrites IN with payloads in ORDER (keys of ORDER that IN holds), then IN's other entries in their old
//       offset order. Writes OUT.tmp then renames.
//   osk-pakorder verify A.osk B.osk
//       Same keys, types, flags, sizes, names and payload bytes (exit 1 on any difference).
//   osk-pakorder stats PAK ORDER.txt
//       How much of PAK the order covers and how many ORDER-adjacent pairs are file-adjacent.
#include "pak_read.h"

#include <common/pak_writer.h>
#include <osk/cell_ext.h>
#include <osk/collision.h>
#include <osk/hash.h>
#include <osk/mesh.h>
#include <osk/world.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

using namespace oska;

namespace {

struct Pak {
    std::string path;
    PakReader r;
};

std::vector<std::unique_ptr<Pak>> g_paks;
std::vector<u64> g_order;
std::unordered_set<u64> g_seen;

void emit(u64 key) {
    if (key && g_seen.insert(key).second) g_order.push_back(key);
}

bool read_any(u64 key, u16 type, std::vector<u8> &out) {
    for (auto &p : g_paks) {
        const OskPakEntry *e = p->r.find(key);
        if (e && e->type == type && p->r.read(key, out)) return true;
    }
    return false;
}

/* mesh, its collision, its textures */
void emit_mesh(u64 key) {
    if (!key || g_seen.count(key)) return;
    emit(key);
    emit(osk_collision_key(key));
    std::vector<u8> m;
    if (!read_any(key, OSK_ASSET_MESH, m) || m.size() < sizeof(OskMeshHeader)) return;
    const OskMeshHeader *h = (const OskMeshHeader *)m.data();
    if (h->magic != OSK_MESH_MAGIC) return;
    if ((u64)h->material_offset + (u64)h->material_count * sizeof(OskMaterial) > m.size()) return;
    const OskMaterial *mat = (const OskMaterial *)(m.data() + h->material_offset);
    for (u32 i = 0; i < h->material_count; i++) {
        emit(mat[i].diffuse_key);
        emit(mat[i].normal_key);
        emit(mat[i].glow_key);
        emit(mat[i].env_key);
        emit(mat[i].env_mask_key);
    }
}

void emit_terrain(u64 key) {
    if (!key) return;
    emit(key);
    std::vector<u8> t;
    if (!read_any(key, OSK_ASSET_TERRAIN, t) || t.size() < sizeof(OskTerrainHeader)) return;
    const OskTerrainHeader *h = (const OskTerrainHeader *)t.data();
    if (h->magic != OSK_TERRAIN_MAGIC) return;
    for (const auto &q : h->quad)
        for (u32 l = 0; l < OSK_TERRAIN_QUAD_LAYERS; l++) emit(q.layer_keys[l]);
}

void emit_cell(u64 cell_key) {
    std::vector<u8> c;
    if (!read_any(cell_key, OSK_ASSET_CELL, c) || c.size() < sizeof(OskCellHeader)) return;
    const OskCellHeader *h = (const OskCellHeader *)c.data();
    if (h->magic != OSK_CELL_MAGIC) return;
    emit(cell_key);
    emit(osk_synth_key(OSK_ASSET_RECORDS, OSK_CELLX_KIND, (u32)cell_key, (u32)(cell_key >> 32)));
    emit_terrain(h->terrain_key);
    if ((u64)h->mesh_offset + (u64)h->mesh_count * 8 > c.size() ||
        (u64)h->ref_offset + (u64)h->ref_count * sizeof(OskCellRef) > c.size())
        return;
    const u64 *mk = (const u64 *)(c.data() + h->mesh_offset);
    const OskCellRef *refs = (const OskCellRef *)(c.data() + h->ref_offset);
    std::vector<float> rad(h->mesh_count, -1.0f);
    for (u32 i = 0; i < h->ref_count; i++)
        if (refs[i].mesh_index < h->mesh_count) rad[refs[i].mesh_index] = std::max(rad[refs[i].mesh_index], refs[i].sphere[3]);
    std::vector<u32> idx;
    for (u32 m = 0; m < h->mesh_count; m++)
        if (mk[m]) idx.push_back(m);
    std::stable_sort(idx.begin(), idx.end(), [&](u32 a, u32 b) { return rad[a] > rad[b]; });
    for (u32 m : idx) emit_mesh(mk[m]);
    /* O1 batches (off by default at runtime): batch + LOD meshes after the cell's own meshes */
    u32 bt = osk_cell_batch_table_offset(h);
    if (bt && (u64)bt + sizeof(OskCellBatchTable) <= c.size()) {
        const OskCellBatchTable *t = (const OskCellBatchTable *)(c.data() + bt);
        if ((u64)bt + sizeof *t + (u64)t->batch_count * sizeof(OskCellBatch) <= c.size()) {
            const OskCellBatch *b = (const OskCellBatch *)(t + 1);
            for (u32 i = 0; i < t->batch_count; i++) {
                emit_mesh(b[i].mesh_key);
                emit_mesh(b[i].lod_key);
            }
        }
    }
}

/* Hilbert index of (x, y) in a 2^order square (Wikipedia xy2d). */
u64 hilbert(u32 n, u32 x, u32 y) {
    u64 d = 0;
    for (u32 s = n / 2; s > 0; s /= 2) {
        u32 rx = (x & s) > 0, ry = (y & s) > 0;
        d += (u64)s * s * ((3 * rx) ^ ry);
        if (ry == 0) {
            if (rx == 1) {
                x = n - 1 - x;
                y = n - 1 - y;
            }
            std::swap(x, y);
        }
    }
    return d;
}

void emit_world(const Pak &p, u64 world_key) {
    std::vector<u8> w;
    if (!p.r.read(world_key, w) || w.size() < sizeof(OskWorldHeader)) return;
    const OskWorldHeader *h = (const OskWorldHeader *)w.data();
    if (h->magic != OSK_WORLD_MAGIC) return;
    emit(world_key);
    if ((u64)h->cell_offset + (u64)h->cell_count * sizeof(OskWorldCellEntry) > w.size() ||
        (u64)h->lod_offset + (u64)h->lod_count * sizeof(OskWorldLodEntry) > w.size())
        return;
    const OskWorldCellEntry *ce = (const OskWorldCellEntry *)(w.data() + h->cell_offset);
    const OskWorldLodEntry *le = (const OskWorldLodEntry *)(w.data() + h->lod_offset);
    s32 minx = h->min_x, miny = h->min_y;
    u32 span = (u32)std::max(h->max_x - h->min_x, h->max_y - h->min_y) + 1, n = 1;
    while (n < span) n <<= 1;
    /* LOD blocks: coarse levels first (requested at world open), then Hilbert order of their SW cell */
    std::vector<u32> lods(h->lod_count);
    for (u32 i = 0; i < h->lod_count; i++) lods[i] = i;
    auto lod_h = [&](const OskWorldLodEntry &e) {
        s32 x = std::clamp((s32)e.grid_x - minx, 0, (s32)n - 1), y = std::clamp((s32)e.grid_y - miny, 0, (s32)n - 1);
        return hilbert(n, (u32)x, (u32)y);
    };
    std::stable_sort(lods.begin(), lods.end(), [&](u32 a, u32 b) {
        if (le[a].level != le[b].level) return le[a].level > le[b].level;
        return lod_h(le[a]) < lod_h(le[b]);
    });
    for (u32 i : lods) {
        if (le[i].kind == 2) emit(le[i].mesh_key); /* OSKB tree billboard block (atlas textures follow its mesh use) */
        else emit_mesh(le[i].mesh_key);
    }
    std::vector<u32> cells(h->cell_count);
    for (u32 i = 0; i < h->cell_count; i++) cells[i] = i;
    std::vector<u64> hk(h->cell_count);
    for (u32 i = 0; i < h->cell_count; i++) hk[i] = hilbert(n, (u32)(ce[i].grid_x - minx), (u32)(ce[i].grid_y - miny));
    std::stable_sort(cells.begin(), cells.end(), [&](u32 a, u32 b) { return hk[a] < hk[b]; });
    for (u32 i : cells)
        emit_cell(osk_synth_key(OSK_ASSET_CELL, h->world_form_id, (u32)(s32)ce[i].grid_x, (u32)(s32)ce[i].grid_y));
}

int cmd_order(int argc, char **argv) {
    std::string data, out;
    for (int i = 0; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--data" && i + 1 < argc) data = argv[++i];
        else if (a == "--out" && i + 1 < argc) out = argv[++i];
    }
    if (data.empty()) data = std::string(getenv("HOME") ? getenv("HOME") : ".") + "/OpenSK-Vita-data/";
    if (data.back() != '/') data += '/';
    if (out.empty()) out = data + "pak_order.txt";
    /* exterior worlds (Tamriel first: the slice starts there), interiors, then the paks holding meshes/textures */
    const char *names[] = {"world_tamriel.osk", "world_whiterun.osk", "interiors.osk", "meshes.osk", "textures.osk",
                           "collision.osk"};
    for (const char *n : names) {
        auto p = std::make_unique<Pak>();
        p->path = data + n;
        std::string err;
        if (!p->r.open(p->path, &err)) {
            std::fprintf(stderr, "osk-pakorder: %s\n", err.c_str());
            continue;
        }
        g_paks.push_back(std::move(p));
    }
    for (auto &p : g_paks) {
        if (p->path.find("/world_") == std::string::npos) continue;
        for (const auto &e : p->r.entries()) {
            if (e.type != OSK_ASSET_WORLD) continue;
            std::vector<u8> w;
            if (!p->r.read(e.key, w) || w.size() < 4 || *(const u32 *)w.data() != OSK_WORLD_MAGIC) continue;
            size_t before = g_order.size();
            emit_world(*p, e.key);
            std::fprintf(stderr, "osk-pakorder: %s world %016llx: %zu keys\n", p->path.c_str(),
                         (unsigned long long)e.key, g_order.size() - before);
        }
    }
    for (auto &p : g_paks) {
        if (p->path.find("/interiors.osk") == std::string::npos) continue;
        std::vector<std::pair<u32, u64>> ints;
        for (const auto &e : p->r.entries()) {
            if (e.type != OSK_ASSET_CELL) continue;
            std::vector<u8> c;
            if (!p->r.read(e.key, c) || c.size() < sizeof(OskCellHeader)) continue;
            const OskCellHeader *h = (const OskCellHeader *)c.data();
            if (h->magic == OSK_CELL_MAGIC) ints.push_back({h->form_id, e.key});
        }
        std::sort(ints.begin(), ints.end());
        size_t before = g_order.size();
        for (auto &c : ints) emit_cell(c.second);
        std::fprintf(stderr, "osk-pakorder: %zu interiors: %zu keys\n", ints.size(), g_order.size() - before);
    }
    FILE *f = std::fopen(out.c_str(), "w");
    if (!f) { std::fprintf(stderr, "osk-pakorder: cannot write %s\n", out.c_str()); return 1; }
    std::fprintf(f, "# osk-pakorder order (T-R2): one key per line, first use first\n");
    for (u64 k : g_order) std::fprintf(f, "%016llx\n", (unsigned long long)k);
    std::fclose(f);
    std::fprintf(stderr, "osk-pakorder: %zu keys -> %s\n", g_order.size(), out.c_str());
    return 0;
}

bool load_order(const std::string &path, std::vector<u64> &keys) {
    FILE *f = std::fopen(path.c_str(), "r");
    if (!f) return false;
    char line[128];
    while (std::fgets(line, sizeof line, f)) {
        if (line[0] == '#' || line[0] == '\n') continue;
        keys.push_back(std::strtoull(line, nullptr, 16));
    }
    std::fclose(f);
    return true;
}

struct RawPak {
    OskPakHeader h{};
    std::vector<OskPakEntry> toc;
    std::vector<char> names;
    FILE *f = nullptr;
    ~RawPak() { if (f) std::fclose(f); }
    bool open(const std::string &p) {
        f = std::fopen(p.c_str(), "rb");
        if (!f || std::fread(&h, sizeof h, 1, f) != 1 || h.magic != OSK_PAK_MAGIC || h.version != OSK_PAK_VERSION)
            return false;
        toc.resize(h.entry_count);
        if (std::fseek(f, (long)h.toc_offset, SEEK_SET) != 0 ||
            (h.entry_count && std::fread(toc.data(), sizeof(OskPakEntry), toc.size(), f) != toc.size()))
            return false;
        if (h.names_offset && h.names_size) {
            names.resize(h.names_size);
            if (std::fseek(f, (long)h.names_offset, SEEK_SET) != 0 || std::fread(names.data(), 1, names.size(), f) != names.size())
                return false;
        }
        return true;
    }
    std::string name(const OskPakEntry &e) const {
        if (e.name_offset == 0xFFFFFFFFu || e.name_offset >= names.size()) return {};
        return std::string(names.data() + e.name_offset);
    }
    bool read(const OskPakEntry &e, std::vector<u8> &out) const {
        out.resize(e.size);
        return std::fseek(f, (long)e.offset, SEEK_SET) == 0 && (!e.size || std::fread(out.data(), 1, e.size, f) == e.size);
    }
};

int cmd_apply(const std::string &in, const std::string &order_path, const std::string &out) {
    RawPak src;
    std::vector<u64> order;
    if (!src.open(in)) { std::fprintf(stderr, "osk-pakorder: cannot read %s\n", in.c_str()); return 1; }
    if (!load_order(order_path, order)) { std::fprintf(stderr, "osk-pakorder: cannot read %s\n", order_path.c_str()); return 1; }
    std::unordered_map<u64, u32> by_key;
    for (u32 i = 0; i < src.toc.size(); i++) by_key[src.toc[i].key] = i;
    std::vector<u32> seq;
    std::vector<u8> used(src.toc.size(), 0);
    for (u64 k : order) {
        auto it = by_key.find(k);
        if (it == by_key.end() || used[it->second]) continue;
        used[it->second] = 1;
        seq.push_back(it->second);
    }
    size_t ordered = seq.size();
    std::vector<u32> rest;
    for (u32 i = 0; i < src.toc.size(); i++)
        if (!used[i]) rest.push_back(i);
    std::sort(rest.begin(), rest.end(), [&](u32 a, u32 b) { return src.toc[a].offset < src.toc[b].offset; });
    seq.insert(seq.end(), rest.begin(), rest.end());
    std::string tmp = out + ".tmp";
    osk::PakWriter w;
    if (!w.open(tmp, src.h.build_id)) { std::fprintf(stderr, "osk-pakorder: cannot write %s\n", tmp.c_str()); return 1; }
    std::vector<u8> buf;
    u64 bytes = 0;
    for (u32 i : seq) {
        const OskPakEntry &e = src.toc[i];
        if (!src.read(e, buf) || !w.add(e.key, e.type, buf.data(), buf.size(), src.name(e), e.flags, e.raw_size)) {
            std::fprintf(stderr, "osk-pakorder: copy failed for key %016llx\n", (unsigned long long)e.key);
            std::remove(tmp.c_str());
            return 1;
        }
        bytes += e.size;
    }
    if (!w.finish()) { std::remove(tmp.c_str()); std::fprintf(stderr, "osk-pakorder: finish failed\n"); return 1; }
    if (src.h.flags) { /* PakWriter writes flags 0: carry the source header flags over */
        FILE *f = std::fopen(tmp.c_str(), "r+b");
        OskPakHeader h{};
        if (f && std::fread(&h, sizeof h, 1, f) == 1) {
            h.flags = src.h.flags;
            std::fseek(f, 0, SEEK_SET);
            std::fwrite(&h, sizeof h, 1, f);
        }
        if (f) std::fclose(f);
    }
    if (std::rename(tmp.c_str(), out.c_str()) != 0) { std::fprintf(stderr, "osk-pakorder: rename failed\n"); return 1; }
    std::fprintf(stderr, "osk-pakorder: %s: %zu entries (%zu in access order, %zu kept in old order), %.1f MB -> %s\n",
                 in.c_str(), seq.size(), ordered, rest.size(), bytes / 1e6, out.c_str());
    return 0;
}

int cmd_verify(const std::string &a, const std::string &b) {
    RawPak A, B;
    if (!A.open(a) || !B.open(b)) { std::fprintf(stderr, "osk-pakorder: cannot open inputs\n"); return 1; }
    if (A.toc.size() != B.toc.size() || A.h.build_id != B.h.build_id || A.h.flags != B.h.flags) {
        std::fprintf(stderr, "osk-pakorder: header differs (entries %zu vs %zu)\n", A.toc.size(), B.toc.size());
        return 1;
    }
    std::vector<u8> x, y;
    for (size_t i = 0; i < A.toc.size(); i++) {
        const OskPakEntry &ea = A.toc[i], &eb = B.toc[i];
        if (ea.key != eb.key || ea.size != eb.size || ea.raw_size != eb.raw_size || ea.type != eb.type ||
            ea.flags != eb.flags || A.name(ea) != B.name(eb) || (eb.offset % OSK_PAK_DATA_ALIGN) != 0 ||
            (i && B.toc[i - 1].key >= eb.key)) {
            std::fprintf(stderr, "osk-pakorder: entry %zu (key %016llx) differs\n", i, (unsigned long long)ea.key);
            return 1;
        }
        if (!A.read(ea, x) || !B.read(eb, y) || x != y) {
            std::fprintf(stderr, "osk-pakorder: payload of %016llx differs\n", (unsigned long long)ea.key);
            return 1;
        }
    }
    std::printf("osk-pakorder: %s == %s (%zu entries, payloads identical)\n", a.c_str(), b.c_str(), A.toc.size());
    return 0;
}

int cmd_stats(const std::string &pak, const std::string &order_path) {
    RawPak p;
    std::vector<u64> order;
    if (!p.open(pak) || !load_order(order_path, order)) { std::fprintf(stderr, "osk-pakorder: cannot open inputs\n"); return 1; }
    std::unordered_map<u64, const OskPakEntry *> by_key;
    for (const auto &e : p.toc) by_key[e.key] = &e;
    const OskPakEntry *prev = nullptr;
    size_t covered = 0, adjacent = 0, near64k = 0;
    u64 bytes = 0, total = 0;
    for (const auto &e : p.toc) total += e.size;
    for (u64 k : order) {
        auto it = by_key.find(k);
        if (it == by_key.end()) continue;
        const OskPakEntry *e = it->second;
        covered++;
        bytes += e->size;
        if (prev) {
            u64 end = OSK_ALIGN_UP(prev->offset + prev->size, (u64)OSK_PAK_DATA_ALIGN);
            adjacent += e->offset == end;
            near64k += e->offset >= prev->offset + prev->size && e->offset - (prev->offset + prev->size) < 65536;
        }
        prev = e;
    }
    std::printf("%s: %zu/%zu entries in the order (%.1f of %.1f MB); order-adjacent pairs file-adjacent %zu, gap < 64 KiB %zu\n",
                pak.c_str(), covered, p.toc.size(), bytes / 1e6, total / 1e6, adjacent, near64k);
    return 0;
}

}  // namespace

int main(int argc, char **argv) {
    std::string c = argc > 1 ? argv[1] : "";
    if (c == "order") return cmd_order(argc - 2, argv + 2);
    if (c == "apply" && argc == 5) return cmd_apply(argv[2], argv[3], argv[4]);
    if (c == "verify" && argc == 4) return cmd_verify(argv[2], argv[3]);
    if (c == "stats" && argc == 4) return cmd_stats(argv[2], argv[3]);
    std::fprintf(stderr,
                 "usage: osk-pakorder order --data DIR/ [--out ORDER.txt]\n"
                 "       osk-pakorder apply IN.osk ORDER.txt OUT.osk\n"
                 "       osk-pakorder verify A.osk B.osk\n"
                 "       osk-pakorder stats PAK ORDER.txt\n");
    return 2;
}
