// asset/mesh_brim.h: every open edge a mesh has in full is an edge of its detail levels again, whatever else they leave out, so
// that pieces side by side meet at any distance (where one can stand: the hem of a rock gets none). Made-up meshes, no game data.
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <tuple>
#include <utility>

extern "C" {
#include "asset/mesh_brim.h"
#include "asset/mesh_runs.h"
}
#include "gfx/gfx_meshlod.h"
#include "mesh_brim_piece.h"

static int g_failures;
#define CHECK(c) \
    do { \
        if (!(c)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c); g_failures++; } \
    } while (0)

using Place = std::tuple<s16, s16, s16>;
using Edges = std::map<std::pair<Place, Place>, u32>;

static const OskMeshHeader *head(const std::vector<u8> &m) { return (const OskMeshHeader *)m.data(); }
static const OskSubmesh *subs_of(const std::vector<u8> &m) { return (const OskSubmesh *)(m.data() + head(m)->submesh_offset); }
static const u16 *indices(const std::vector<u8> &m) { return (const u16 *)(m.data() + head(m)->index_offset); }

static void add_edges(Edges &e, const std::vector<u8> &m, u32 sub, const u16 *ix, u32 count) {
    auto place = [&](u16 i) {
        s16 p[3];
        std::memcpy(p, m.data() + head(m)->vertex_offset + (subs_of(m)[sub].vertex_first + i) * (u32)head(m)->vertex_stride, sizeof p);
        return Place(p[0], p[1], p[2]);
    };
    for (u32 i = 0; i + 2 < count; i += 3)
        for (u32 k = 0; k < 3; k++) {
            Place a = place(ix[i + k]), b = place(ix[i + (k + 1) % 3]);
            if (a != b) e[a < b ? std::make_pair(a, b) : std::make_pair(b, a)]++;
        }
}

// Does edge e run along one of these, no further off than `thin`? (Then nobody sees the gap.)
static bool beside(const std::vector<u8> &m, const std::pair<Place, Place> &e, const Edges &level, f32 thin) {
    const f32 *k = head(m)->pos_scale;
    auto at = [&](const Place &p) { return std::array<f32, 3>{(f32)std::get<0>(p) * k[0], (f32)std::get<1>(p) * k[1], (f32)std::get<2>(p) * k[2]}; };
    for (const auto &l : level) {
        const auto a = at(l.first.first), b = at(l.first.second);
        bool both = true;
        for (const Place *q : {&e.first, &e.second}) {
            const auto p = at(*q);
            f32 ab = 0.f, ap = 0.f, d = 0.f;
            for (int i = 0; i < 3; i++) ab += (b[i] - a[i]) * (b[i] - a[i]), ap += (p[i] - a[i]) * (b[i] - a[i]);
            const f32 t = std::min(1.f, std::max(0.f, ap / ab));
            for (int i = 0; i < 3; i++) d += (a[i] + t * (b[i] - a[i]) - p[i]) * (a[i] + t * (b[i] - a[i]) - p[i]);
            both = both && d <= thin * thin;
        }
        if (both) return true;
    }
    return false;
}

// How many of the full mesh's open edges level `l` has not, with its own lists (lv == NULL) or the new ones (which may leave out
// what is thinner than 1/32 of what the level is off by).
static u32 missing(const std::vector<u8> &m, const OskMeshLevels *lv, u32 l, u32 subs, u32 *open_out) {
    const OskMeshLodRange *own = osk_meshlod_ranges(osk_meshlod_table(head(m), (u32)m.size()));
    Edges full, level;
    for (u32 s = 0; s < subs; s++) {
        const OskMeshLodRange r = (lv ? osk_mesh_levels_ranges(lv) : own)[l * head(m)->submesh_count + s];
        add_edges(full, m, s, indices(m) + subs_of(m)[s].index_first, subs_of(m)[s].index_count);
        add_edges(level, m, s, (lv ? osk_mesh_levels_indices(lv) : indices(m)) + r.index_first, r.index_count);
    }
    u32 lost = 0, open = 0;
    const f32 thin = lv ? osk_meshlod_table(head(m), (u32)m.size())->error[l] / 32.f * 1.05f : 0.f;
    for (const auto &e : full) open += e.second == 1, lost += e.second == 1 && !level.count(e.first) && !(lv && beside(m, e.first, level, thin));
    *open_out = open;
    return lost;
}

static void check_levels(const std::vector<u8> &m, const OskMeshLevels *lv, u32 brimmed) {
    const u32 ns = head(m)->submesh_count;
    const OskMeshLodRange *own = osk_meshlod_ranges(osk_meshlod_table(head(m), (u32)m.size())), *r = osk_mesh_levels_ranges(lv);
    CHECK(lv->levels == 2 && lv->submeshes == ns);
    u32 at = 0;
    for (u32 k = 0; k < 2 * ns; k++) {
        const u16 *ix = osk_mesh_levels_indices(lv) + r[k].index_first;
        CHECK(r[k].index_first == at && r[k].index_count % 3 == 0); // one behind the other: neighbours go out in one draw
        at += r[k].index_count;
        CHECK(!std::memcmp(ix, indices(m) + own[k].index_first, own[k].index_count * 2)); // the level itself is as it was
        CHECK(k % ns < brimmed ? r[k].index_count > own[k].index_count : r[k].index_count == own[k].index_count);
        CHECK(r[k].index_count < subs_of(m)[k % ns].index_count);
        for (u32 i = 0; i < r[k].index_count; i++) CHECK(ix[i] < subs_of(m)[k % ns].vertex_count);
    }
    CHECK(at == lv->index_count);
}

int main() {
    for (u32 subs = 1; subs <= 3; subs++) {
        const std::vector<u8> m = make_piece(subs);
        OskMeshLevels *lv = osk_mesh_levels_build(m.data(), (u32)m.size());
        CHECK(lv != nullptr);
        if (!lv) return 1;
        check_levels(m, lv, subs);
        for (u32 l = 0; l < 2; l++) {
            u32 open;
            CHECK(missing(m, nullptr, l, subs, &open) == open && open == (2 * subs + 2) * kPieceSquares); // the shared edges are none
            CHECK(missing(m, lv, l, subs, &open) == 0);
        }
        { // the runs' boxes are for these lists: every triangle lies in one, the brim's too
            OskMeshRuns *runs = osk_mesh_runs_build(m.data(), (u32)m.size(), lv);
            CHECK(runs && runs->levels == 3 && runs->submeshes == subs);
            for (u32 k = 0; runs && k < 3 * subs; k++) {
                const u32 s = k % subs, first = osk_mesh_runs_first(runs)[k], nr = osk_mesh_runs_first(runs)[k + 1] - first;
                const u16 *ix = k < subs ? indices(m) + subs_of(m)[s].index_first : osk_mesh_levels_indices(lv) + osk_mesh_levels_ranges(lv)[k - subs].index_first;
                const u32 n = k < subs ? subs_of(m)[s].index_count : osk_mesh_levels_ranges(lv)[k - subs].index_count;
                CHECK(nr == (n / 3 < OSK_RUN_MIN_TRIS ? 1 : (n / 3 + OSK_RUN_TRIS - 1) / OSK_RUN_TRIS));
                for (u32 i = 0; i < n; i++) {
                    const OskMeshRun *b = osk_mesh_runs_run(runs) + first + (nr > 1 ? i / (OSK_RUN_TRIS * 3) : 0);
                    s16 p[3];
                    std::memcpy(p, m.data() + head(m)->vertex_offset + (subs_of(m)[s].vertex_first + ix[i]) * (u32)head(m)->vertex_stride, sizeof p);
                    for (int a = 0; a < 3; a++) CHECK(p[a] >= b->lo[a] && p[a] <= b->hi[a]);
                }
            }
            std::free(runs);
        }
        std::free(lv);
    }
    { // leaves and panes stay as they are, the wall beside them does not
        for (u32 flag : {OSK_MAT_ALPHA_TEST, OSK_MAT_ALPHA_BLEND, OSK_MAT_WATER}) {
            const std::vector<u8> m = make_piece(2, false, flag);
            OskMeshLevels *lv = osk_mesh_levels_build(m.data(), (u32)m.size());
            CHECK(lv != nullptr);
            if (lv) check_levels(m, lv, 1);
            std::free(lv);
            const std::vector<u8> only = make_piece(1, false, flag);
            CHECK(!osk_mesh_levels_build(only.data(), (u32)only.size()));
        }
    }
    { // nothing is open: nothing to do
        const std::vector<u8> m = make_piece(1, true);
        CHECK(!osk_mesh_levels_build(m.data(), (u32)m.size()));
    }
    { // the hem of a rock fits no neighbour: its levels stay as they are
        const std::vector<u8> m = make_piece(1, false, 0, true);
        CHECK(!osk_mesh_levels_build(m.data(), (u32)m.size()));
    }
    { // a flat sheet with straight edges misses nothing
        std::vector<u8> m = make_piece(1);
        for (u32 v = 0; v < head(m)->vertex_count; v++) {
            const u32 row = kPieceSquares + 1;
            const s16 q[3] = {(s16)(v % row * 250), 0, (s16)(v / row * 250)};
            std::memcpy(m.data() + head(m)->vertex_offset + v * head(m)->vertex_stride, q, sizeof q);
        }
        CHECK(!osk_mesh_levels_build(m.data(), (u32)m.size()));
    }
    { // in the sheet itself: one triangle where the level falls short of the edge, none where it reaches past it
        std::vector<u8> m = make_piece(1);
        const u32 row = kPieceSquares + 1;
        for (u32 v = 0; v < head(m)->vertex_count; v++) {
            const u32 x = v % row, z = v / row;
            // (the lower edge: every odd corner 1 unit further out, or in)
            const s16 q[3] = {(s16)(x * 250), 0, (s16)(z * 250 + (z == 0 && (x & 1u) ? (x < row / 2 ? -25 : 25) : 0))};
            std::memcpy(m.data() + head(m)->vertex_offset + v * head(m)->vertex_stride, q, sizeof q);
        }
        OskMeshLevels *lv = osk_mesh_levels_build(m.data(), (u32)m.size());
        CHECK(lv != nullptr);
        if (lv) {
            const OskMeshLodRange *own = osk_meshlod_ranges(osk_meshlod_table(head(m), (u32)m.size()));
            CHECK(osk_mesh_levels_ranges(lv)[0].index_count == own[0].index_count + 3 * kPieceSquares / 4);
        }
        std::free(lv);
    }
    { // a level that leaves a submesh out still does; one that would need more than all of it takes all of it
        std::vector<u8> m = make_piece(2);
        OskMeshLodRange *r = (OskMeshLodRange *)(m.data() + head(m)->reserved[0] + sizeof(OskMeshLodTable));
        OskSubmesh *sm = (OskSubmesh *)(m.data() + head(m)->submesh_offset);
        r[3].index_count = 0;
        sm[0].index_count = r[0].index_count + 6; // (half a sheet: rows of the full list)
        OskMeshLevels *lv = osk_mesh_levels_build(m.data(), (u32)m.size());
        CHECK(lv && osk_mesh_levels_ranges(lv)[3].index_count == 0);
        CHECK(lv && osk_mesh_levels_ranges(lv)[0].index_count == sm[0].index_count &&
              !std::memcmp(osk_mesh_levels_indices(lv) + osk_mesh_levels_ranges(lv)[0].index_first, indices(m) + sm[0].index_first, sm[0].index_count * 2));
        std::free(lv);
    }
    { // damaged, or of another kind
        const std::vector<u8> good = make_piece(1);
        std::vector<u8> m = good;
        ((u16 *)(m.data() + head(m)->index_offset))[7] = 0xFFFF;
        CHECK(!osk_mesh_levels_build(m.data(), (u32)m.size()));
        m = good;
        ((u16 *)(m.data() + head(m)->index_offset))[head(m)->index_count + 7] = 0xFFFF;
        CHECK(!osk_mesh_levels_build(m.data(), (u32)m.size()));
        CHECK(!osk_mesh_levels_build(good.data(), 64) && !osk_mesh_levels_build(good.data(), head(good)->index_offset + 100));
        m = good;
        ((OskMeshHeader *)m.data())->flags = 0;
        CHECK(!osk_mesh_levels_build(m.data(), (u32)m.size()));
        m = good;
        ((OskMaterial *)(m.data() + head(m)->material_offset))->shader_class = OSK_SHADER_LOD;
        CHECK(!osk_mesh_levels_build(m.data(), (u32)m.size()));
        for (u32 v = 0; v < head(good)->vertex_count; v++) { // all at one place: no edges at all
            m = v ? m : good;
            std::memset(m.data() + head(m)->vertex_offset + v * head(m)->vertex_stride, 0, 6);
        }
        CHECK(!osk_mesh_levels_build(m.data(), (u32)m.size()));
    }
    std::printf("mesh_brim_test: %d failures\n", g_failures);
    return g_failures != 0;
}
