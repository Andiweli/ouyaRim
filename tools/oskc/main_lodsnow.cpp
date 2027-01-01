// osk-lodsnow: which vertices of the converted object LOD blocks (.bto) belong to the game's snow shapes -> lodsnow.osk
// (osk/lodsnow.h). T-LODSNOW.
//
//   osk-lodsnow --list meshes.txt --pak meshes.osk [--pak overlay.osk]... [--data <Skyrim/Data>] [--out lodsnow.osk]
//
// Reads the install and the paks READ-ONLY. The paks are the mesh paks the app mounts, in mount order (a later one wins):
// the table describes exactly those payloads. Every payload vertex is matched to a source vertex by position, normal
// and, where a bare and a snow shape share both, texture coordinate.
#include "bsa.h"
#include "mesh.h"
#include "nif.h"
#include "pak_read.h"
#include "texture_driver.h"
#include "util.h"

#include "common/pak_writer.h"

#include <osk/hash.h>
#include <osk/lodsnow.h>
#include <osk/mesh.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

using namespace oska;

namespace {

struct Src { s16 q[3]; s8 n[3]; f32 uv[2]; u8 snow; };

u64 cell(int x, int y, int z) {
    return ((u64)(u16)(s16)x << 32) | ((u64)(u16)(s16)y << 16) | (u64)(u16)(s16)z;
}

void leb(std::vector<u8> &out, u32 v) {
    do {
        u8 b = v & 0x7F;
        v >>= 7;
        out.push_back(v ? b | 0x80 : b);
    } while (v);
}

}  // namespace

int main(int argc, char **argv) {
    std::string data = default_skyrim_data_dir(), out = "lodsnow.osk", list;
    std::vector<std::unique_ptr<PakReader>> paks;
    std::string err;
    bool usage = false;
    for (int i = 1; i < argc && !usage; i++) {
        std::string a = argv[i];
        if (i + 1 >= argc) usage = true;
        else if (a == "--data") data = argv[++i];
        else if (a == "--out") out = argv[++i];
        else if (a == "--list") list = argv[++i];
        else if (a == "--pak") {
            paks.emplace_back(new PakReader);
            if (!paks.back()->open(argv[++i], &err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
        } else usage = true;
    }
    if (usage || list.empty() || paks.empty()) {
        std::fprintf(stderr, "usage: osk-lodsnow --list meshes.txt --pak meshes.osk [--pak overlay.osk]... [--data DIR] "
                             "[--out lodsnow.osk]\n");
        return 2;
    }
    BsaSet set;
    if (!set.open_data_dir(data, {"Meshes"}, &err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }

    std::vector<OskLodSnowEntry> ents;
    std::vector<u8> runs;
    u64 nv_total = 0, nv_snow = 0, nv_tie = 0, nv_miss = 0;
    u32 skipped = 0, hd = 0, plain = 0, mixed = 0, not_in_pak = 0;
    std::ifstream lf(list);
    for (std::string p; std::getline(lf, p);) {
        while (!p.empty() && p.back() == '\r') p.pop_back();
        p = norm_path(p);
        if (!ends_with(p, ".bto")) continue;
        const u64 key = osk_path_key(p.c_str());
        std::vector<u8> pl;
        bool have = false;
        for (size_t k = paks.size(); k-- > 0 && !have;) have = paks[k]->find(key) && paks[k]->read(key, pl, &err);
        if (!have) { not_in_pak++; continue; }
        OskMeshHeader h;
        if (pl.size() < sizeof h) { skipped++; continue; }
        std::memcpy(&h, pl.data(), sizeof h);
        std::vector<u8> d;
        NifFile nif;
        NifParseOptions po;
        if (h.magic != OSK_MESH_MAGIC || h.vertex_format != OSK_VF_STATIC || !set.extract(p, d, &err) ||
            !nif_parse(d.data(), d.size(), po, nif, err)) {
            std::printf("skipped %s (%s)\n", p.c_str(), err.c_str());
            skipped++;
            continue;
        }
        std::unordered_map<u64, std::vector<Src>> src;
        u32 n_hd = 0, n_plain = 0;
        for (const NifGeom &g : nif.geoms) {
            const bool is_hd = g.name == "objsnowHD", is_plain = g.name == "objsnow";
            n_hd += is_hd;
            n_plain += is_plain;
            for (size_t i = 0; i < g.pos.size() / 3; i++) {
                Src s{};
                for (int k = 0; k < 3; k++) {
                    s.q[k] = (s16)std::clamp(std::round((g.pos[i * 3 + k] - h.pos_bias[k]) / h.pos_scale[k]), -32767.f, 32767.f);
                    s.n[k] = g.nrm.empty() ? (k == 2 ? 127 : 0) : (s8)std::lround(std::clamp(g.nrm[i * 3 + k], -1.f, 1.f) * 127.f);
                }
                for (int k = 0; k < 2; k++) s.uv[k] = g.uv.empty() ? 0.f : g.uv[i * 2 + k];
                s.snow = is_hd || is_plain;
                src[cell(s.q[0], s.q[1], s.q[2])].push_back(s);
            }
        }
        if (n_hd && n_plain) mixed++;
        OskLodSnowEntry e{};
        e.mesh_key = key;
        e.src_size = (u32)pl.size();
        e.header_hash = osk_lodsnow_hash(&h, sizeof h);
        e.vertex_count = h.vertex_count;
        if (const size_t dot = p.find('.'); p.compare(dot, 3, ".8.") == 0) e.flags = OSK_LODSNOW_AS_HD; // <world>.<level>.<x>.<y>.bto
        e.data_first = (u32)runs.size();
        std::vector<u8> is_snow(h.vertex_count);
        u32 snow_here = 0;
        for (u32 v = 0; v < h.vertex_count; v++) {
            const u8 *b = pl.data() + h.vertex_offset + (size_t)v * h.vertex_stride;
            s16 q[3];
            s8 n[3];
            u16 uv[2];
            std::memcpy(q, b, 6);
            std::memcpy(n, b + 8, 3);
            std::memcpy(uv, b + 12, 4);
            f32 best = 1e30f;
            bool seen[2] = {false, false};
            for (int r = 0; r < 2 && best > 1e29f; r++) // r 1: float rounding put the source one step away
                for (int dx = -r; dx <= r; dx++)
                    for (int dy = -r; dy <= r; dy++)
                        for (int dz = -r; dz <= r; dz++) {
                            auto it = src.find(cell(q[0] + dx, q[1] + dy, q[2] + dz));
                            if (it == src.end()) continue;
                            for (const Src &s : it->second) {
                                f32 dist = 0;
                                for (int k = 0; k < 3; k++) dist += std::fabs((f32)s.n[k] - (f32)n[k]) * (1.f / 127.f);
                                for (int k = 0; k < 2; k++) {
                                    f32 du = s.uv[k] - f16_to_f32(uv[k]);
                                    dist += 4.f * std::fabs(du - std::round(du)); // the converter may shift by integers
                                }
                                if (dist < best - 1e-3f) seen[0] = seen[1] = false;
                                if (dist < best + 1e-3f) seen[s.snow] = true;
                                if (dist < best) { best = dist; is_snow[v] = s.snow; }
                            }
                        }
            nv_miss += best > 1e29f;
            nv_tie += seen[0] && seen[1];
            snow_here += is_snow[v];
        }
        nv_total += h.vertex_count;
        nv_snow += snow_here;
        if (snow_here) {
            (n_hd ? hd : plain)++;
            for (u32 v = 0, state = 0; v < h.vertex_count; state ^= 1) {
                u32 f = v;
                while (v < h.vertex_count && is_snow[v] == state) v++;
                leb(runs, v - f);
            }
        }
        e.data_size = (u32)runs.size() - e.data_first;
        ents.push_back(e);
    }
    std::sort(ents.begin(), ents.end(), [](const OskLodSnowEntry &a, const OskLodSnowEntry &b) { return a.mesh_key < b.mesh_key; });
    OskLodSnowHeader hd_{};
    hd_.magic = OSK_LODSNOW_MAGIC;
    hd_.version = OSK_LODSNOW_VERSION;
    hd_.header_size = sizeof hd_;
    hd_.entry_count = (u32)ents.size();
    hd_.entry_offset = sizeof hd_;
    hd_.data_offset = (u32)(sizeof hd_ + ents.size() * sizeof(OskLodSnowEntry));
    hd_.data_size = (u32)runs.size();
    std::vector<u8> payload((const u8 *)&hd_, (const u8 *)&hd_ + sizeof hd_);
    payload.insert(payload.end(), (const u8 *)ents.data(), (const u8 *)(ents.data() + ents.size()));
    payload.insert(payload.end(), runs.begin(), runs.end());
    osk::PakWriter pw;
    if (!pw.open(out) ||
        !pw.add(osk_path_key(OSK_LODSNOW_KEY_PATH), OSK_ASSET_RAW, payload.data(), payload.size(), OSK_LODSNOW_KEY_PATH) ||
        !pw.finish()) {
        std::fprintf(stderr, "error: cannot write %s\n", out.c_str());
        return 1;
    }
    std::printf("wrote %s: %zu object LOD meshes (%u with HD snow, %u with plain snow, %u have both; %u skipped, %u not in the "
                "paks), %llu of %llu vertices snow, %llu ambiguous, %llu unmatched, %zu B payload\n",
                out.c_str(), ents.size(), hd, plain, mixed, skipped, not_in_pak, (unsigned long long)nv_snow,
                (unsigned long long)nv_total, (unsigned long long)nv_tie, (unsigned long long)nv_miss, payload.size());
    return 0;
}
