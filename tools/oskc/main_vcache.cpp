// osk-vcache (T-E6): post-transform vertex-cache statistics of every OSKM mesh in one or more paks (HOST analysis).
//   osk-vcache [--names list.txt]... [--top N] [--json out.json] pak.osk ...
// Per submesh: triangles, stored vertices, vertices referenced, byte-identical vertex groups (what an exact weld would
// leave), and transformed vertices under FIFO 16/24/32 and LRU 16/32 caches for
//   cur   the index order as stored,
//   vc    meshopt_optimizeVertexCache on the stored vertices (index reorder only),
//   weld  exact weld (byte-identical vertices merged) + meshopt_optimizeVertexCache.
// Cache models are assumptions (SGX543's post-transform cache organisation is not documented); results are HOST.
#include "pak_read.h"

#include <meshoptimizer.h>
#include <osk/hash.h>
#include <osk/mesh.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

using namespace oska;

namespace {

enum { M_F16, M_F24, M_F32, M_L16, M_L32, NM };
const char *k_model[NM] = {"fifo16", "fifo24", "fifo32", "lru16", "lru32"};
enum { O_CUR, O_VC, O_WELD, NO };
const char *k_order[NO] = {"cur", "vc", "weld"};

u32 sim_fifo(const std::vector<u32> &idx, u32 size) {
    std::vector<u32> q(size, ~0u);
    u32 head = 0, miss = 0;
    for (u32 v : idx) {
        bool hit = false;
        for (u32 k = 0; k < size; k++)
            if (q[k] == v) { hit = true; break; }
        if (hit) continue;
        miss++;
        q[head] = v;
        head = (head + 1) % size;
    }
    return miss;
}

u32 sim_lru(const std::vector<u32> &idx, u32 size) {
    std::vector<u32> c;
    u32 miss = 0;
    for (u32 v : idx) {
        size_t k = 0;
        while (k < c.size() && c[k] != v) k++;
        if (k == c.size()) {
            miss++;
            c.insert(c.begin(), v);
            if (c.size() > size) c.pop_back();
        } else {
            c.erase(c.begin() + (long)k);
            c.insert(c.begin(), v);
        }
    }
    return miss;
}

void sim_all(const std::vector<u32> &idx, double out[NM]) {
    out[M_F16] += sim_fifo(idx, 16);
    out[M_F24] += sim_fifo(idx, 24);
    out[M_F32] += sim_fifo(idx, 32);
    out[M_L16] += sim_lru(idx, 16);
    out[M_L32] += sim_lru(idx, 32);
}

struct Tot {
    double meshes = 0, subs = 0, tris = 0, verts = 0, refverts = 0, weldverts = 0;
    double t[NO][NM] = {};
    void add(const Tot &o) {
        meshes += o.meshes; subs += o.subs; tris += o.tris; verts += o.verts; refverts += o.refverts;
        weldverts += o.weldverts;
        for (int a = 0; a < NO; a++)
            for (int m = 0; m < NM; m++) t[a][m] += o.t[a][m];
    }
};

bool analyse_mesh(const std::vector<u8> &P, Tot &t) {
    if (P.size() < sizeof(OskMeshHeader)) return false;
    const OskMeshHeader *h = (const OskMeshHeader *)P.data();
    if (h->magic != OSK_MESH_MAGIC) return false;
    const u32 stride = h->vertex_stride;
    t.meshes += 1;
    for (u32 si = 0; si < h->submesh_count; si++) {
        const OskSubmesh *sm = (const OskSubmesh *)(P.data() + h->submesh_offset) + si;
        if (!sm->index_count) continue;
        const u8 *vb = P.data() + h->vertex_offset + (size_t)sm->vertex_first * stride;
        const u16 *ib = (const u16 *)(P.data() + h->index_offset) + sm->index_first;
        std::vector<u32> idx(ib, ib + sm->index_count);
        const u32 nv = sm->vertex_count;
        t.subs += 1;
        t.tris += sm->index_count / 3.0;
        t.verts += nv;
        std::vector<u8> used(nv, 0);
        for (u32 v : idx) used[v] = 1;
        for (u8 u : used) t.refverts += u;
        sim_all(idx, t.t[O_CUR]);
        std::vector<u32> o(idx.size());
        meshopt_optimizeVertexCache(o.data(), idx.data(), idx.size(), nv);
        sim_all(o, t.t[O_VC]);
        // exact weld on the stored bytes (lossless)
        std::vector<u32> remap(nv);
        size_t uw = meshopt_generateVertexRemap(remap.data(), idx.data(), idx.size(), vb, nv, stride);
        t.weldverts += (double)uw;
        std::vector<u32> wi(idx.size());
        meshopt_remapIndexBuffer(wi.data(), idx.data(), idx.size(), remap.data());
        meshopt_optimizeVertexCache(o.data(), wi.data(), wi.size(), uw);
        sim_all(o, t.t[O_WELD]);
    }
    return true;
}

void print_tot(FILE *f, const char *name, const Tot &t) {
    double tr = t.tris > 0 ? t.tris : 1;
    std::fprintf(f, "%-22s meshes %6.0f subs %7.0f tris %9.0f verts %9.0f ref %9.0f weld %9.0f (%.1f%% fewer) v/tri %.3f->%.3f\n",
                 name, t.meshes, t.subs, t.tris, t.verts, t.refverts, t.weldverts,
                 t.refverts > 0 ? 100.0 * (1.0 - t.weldverts / t.refverts) : 0.0, t.refverts / tr, t.weldverts / tr);
    for (int o = 0; o < NO; o++) {
        std::fprintf(f, "    ACMR %-5s", k_order[o]);
        for (int m = 0; m < NM; m++) std::fprintf(f, " %s %.3f", k_model[m], t.t[o][m] / tr);
        std::fprintf(f, "\n");
    }
}

}  // namespace

int main(int argc, char **argv) {
    std::vector<std::string> paks, name_files;
    std::string json;
    int top = 20;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--names" && i + 1 < argc) name_files.push_back(argv[++i]);
        else if (a == "--top" && i + 1 < argc) top = std::atoi(argv[++i]);
        else if (a == "--json" && i + 1 < argc) json = argv[++i];
        else if (a[0] != '-') paks.push_back(a);
        else {
            std::fprintf(stderr, "usage: osk-vcache [--names list.txt]... [--top N] [--json out.json] pak.osk ...\n");
            return 2;
        }
    }
    std::unordered_map<u64, std::string> names;
    for (const std::string &nf : name_files) {
        std::ifstream in(nf);
        std::string line;
        while (std::getline(in, line)) {
            while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
            if (line.empty()) continue;
            std::string l = line;
            std::transform(l.begin(), l.end(), l.begin(), [](unsigned char c) { return (char)std::tolower(c); });
            std::replace(l.begin(), l.end(), '\\', '/');
            names[osk_path_key(l.c_str())] = line;
        }
    }
    FILE *jf = json.empty() ? nullptr : std::fopen(json.c_str(), "w");
    if (jf) std::fprintf(jf, "{\"label\": \"HOST\", \"paks\": [\n");
    Tot grand;
    for (size_t pi = 0; pi < paks.size(); pi++) {
        PakReader r;
        std::string err;
        if (!r.open(paks[pi], &err)) { std::fprintf(stderr, "%s: %s\n", paks[pi].c_str(), err.c_str()); return 1; }
        Tot pt;
        std::vector<std::pair<double, std::string>> worst;  // (saved transforms fifo16 cur -> weld, name)
        std::map<int, double> hist;                          // ACMR (fifo16, cur) bucket*10 -> triangles
        for (const OskPakEntry &e : r.entries()) {
            std::vector<u8> d;
            if (!r.read(e.key, d, &err)) continue;
            Tot mt;
            if (!analyse_mesh(d, mt)) continue;
            pt.add(mt);
            if (mt.tris > 0) {
                int b = std::min(30, (int)(mt.t[O_CUR][M_F16] / mt.tris * 10.0));
                hist[b] += mt.tris;
            }
            char kb[32];
            std::snprintf(kb, sizeof kb, "%016llx", (unsigned long long)e.key);
            auto it = names.find(e.key);
            char line[512];
            std::snprintf(line, sizeof line, "%s tris %.0f v/tri %.2f->%.2f ACMR16 %.2f->%.2f", it != names.end() ? it->second.c_str() : kb,
                          mt.tris, mt.refverts / std::max(1.0, mt.tris), mt.weldverts / std::max(1.0, mt.tris),
                          mt.t[O_CUR][M_F16] / std::max(1.0, mt.tris), mt.t[O_WELD][M_F16] / std::max(1.0, mt.tris));
            worst.push_back({mt.t[O_CUR][M_F16] - mt.t[O_WELD][M_F16], line});
        }
        print_tot(stdout, paks[pi].substr(paks[pi].find_last_of('/') + 1).c_str(), pt);
        std::printf("    ACMR(fifo16, cur) distribution by triangles:");
        for (auto &kv : hist) std::printf(" [%.1f,%.1f):%.1f%%", kv.first / 10.0, kv.first / 10.0 + 0.1, 100.0 * kv.second / std::max(1.0, pt.tris));
        std::printf("\n");
        std::sort(worst.begin(), worst.end(), [](auto &a, auto &b) { return a.first > b.first; });
        for (int i = 0; i < top && i < (int)worst.size(); i++) std::printf("    top %2d saves %7.0f  %s\n", i + 1, worst[i].first, worst[i].second.c_str());
        grand.add(pt);
        if (jf) {
            std::fprintf(jf, "  {\"pak\": \"%s\", \"meshes\": %.0f, \"tris\": %.0f, \"verts\": %.0f, \"refverts\": %.0f, \"weldverts\": %.0f, \"transforms\": {",
                         paks[pi].c_str(), pt.meshes, pt.tris, pt.verts, pt.refverts, pt.weldverts);
            for (int o = 0; o < NO; o++) {
                std::fprintf(jf, "%s\"%s\": [", o ? ", " : "", k_order[o]);
                for (int m = 0; m < NM; m++) std::fprintf(jf, "%s%.0f", m ? ", " : "", pt.t[o][m]);
                std::fprintf(jf, "]");
            }
            std::fprintf(jf, "}}%s\n", pi + 1 < paks.size() ? "," : "");
        }
    }
    if (paks.size() > 1) print_tot(stdout, "ALL", grand);
    if (jf) { std::fprintf(jf, "]}\n"); std::fclose(jf); }
    return 0;
}
