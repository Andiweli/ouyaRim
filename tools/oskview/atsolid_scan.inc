// T-ALPHA: `osk-view --atsolid-scan OUT.osk` builds the "alpha test never discards" sidecar (osk/atsolid.h) from the
// converted mesh + texture paks. Included by main_view.cpp after Viewer. Derived data: write it only into a NEW
// ~/OpenSK-Vita-data-* directory, never into the repository.
#include "common/pak_writer.h"
#include <osk/atsolid.h>

// Minimum texture alpha (0..255) over the texel box of a UV bounding box, +1 texel, every mip level. Covers wrap and
// clamp addressing (a box at least one texture wide takes the whole level).
static int atsolid_min_alpha(const Texture &t, float u0, float u1, float v0, float v1, int stop_at) {
    int amin = 255;
    for (int l = 0; l < t.mips && amin > stop_at; l++) {
        const int W = t.lw[l], H = t.lh[l];
        const u8 *px = t.level[l].data();
        int x0 = (int)std::floor(u0 * W) - 1, x1 = (int)std::ceil(u1 * W) + 1;
        int y0 = (int)std::floor(v0 * H) - 1, y1 = (int)std::ceil(v1 * H) + 1;
        if (x1 - x0 >= W) { x0 = 0; x1 = W - 1; }
        if (y1 - y0 >= H) { y0 = 0; y1 = H - 1; }
        for (int y = y0; y <= y1 && amin > stop_at; y++) {
            const int yy = ((y % H) + H) % H;
            for (int x = x0; x <= x1; x++) {
                const int a = px[(yy * W + ((x % W) + W) % W) * 4 + 3];
                if (a < amin) amin = a;
            }
        }
    }
    return amin;
}

// Materials of one mesh whose alpha test can never fail at runtime (bit per material index < 32).
static u32 atsolid_mesh(Viewer &vw, const OskMeshHeader *m, u32 size, u64 *tris_tested) {
    if (m->magic != OSK_MESH_MAGIC || m->version != OSK_MESH_VERSION) return 0;
    if (m->vertex_format != OSK_VF_STATIC && m->vertex_format != OSK_VF_STATIC_NM) return 0; // skinned: actor fades, hair
    const u8 *base = (const u8 *)m;
    const OskSubmesh *subs = (const OskSubmesh *)(base + m->submesh_offset);
    const OskMaterial *mats = (const OskMaterial *)(base + m->material_offset);
    const u32 excl = OSK_MAT_ALPHA_BLEND | OSK_MAT_EFFECT | OSK_MAT_WATER | OSK_MAT_SKY | OSK_MAT_REFRACTION | OSK_MAT_DECAL |
                     OSK_MAT_NO_ZWRITE | OSK_MAT_SHADER_ANIM;
    u32 cand = 0;
    for (u32 i = 0; i < m->material_count && i < 32; i++)
        if ((mats[i].flags & OSK_MAT_ALPHA_TEST) && !(mats[i].flags & excl) && mats[i].diffuse_key &&
            mats[i].shader_class != OSK_SHADER_EFFECT && mats[i].shader_class != OSK_SHADER_WATER &&
            mats[i].shader_class != OSK_SHADER_SKY)
            cand |= 1u << i;
    if (!cand) return 0;
    u32 used = 0;
    const OskMeshLodTable *lt = osk_meshlod_table(m, size);
    const u8 *vb = base + m->vertex_offset;
    const u16 *ib = (const u16 *)(base + m->index_offset);
    for (u32 si = 0; si < m->submesh_count && cand; si++) {
        const OskSubmesh &sm = subs[si];
        const u32 mi = sm.material < m->material_count ? sm.material : 0;
        if (!(cand & (1u << mi))) {
            if (mi < 32) used |= 1u << mi;
            continue;
        }
        used |= 1u << mi;
        const OskMaterial &mat = mats[mi];
        const Texture *t = vw.texture(mat.diffuse_key);
        if (!t || !t->w) { cand &= ~(1u << mi); continue; }
        // runtime opacity lower bound: EMIT.a (material alpha) x vertex alpha. Foliage / LOD programs ignore vertex
        // alpha; using it anyway only makes the test stricter.
        const float mat_alpha = mat.alpha > 0 ? mat.alpha : 1.f;
        const int need = mat.alpha_ref + OSK_ATSOLID_MARGIN; // alpha (0..255) must stay above this
        // every index range the renderer may draw: the full submesh and each mesh-LOD level
        std::vector<std::pair<u32, u32>> ranges{{sm.index_first, sm.index_count}};
        if (lt)
            for (u32 l = 1; l <= lt->level_count; l++) {
                const OskMeshLodRange &r = osk_meshlod_ranges(lt)[(l - 1) * m->submesh_count + si];
                ranges.push_back({r.index_first, r.index_count});
            }
        bool ok = true;
        for (auto [first, count] : ranges) {
            for (u32 i = 0; ok && i + 2 < count; i += 3) {
                const u16 *tr = ib + first + i;
                float u0 = 1e30f, u1 = -1e30f, v0 = 1e30f, v1 = -1e30f, va = 1.f;
                for (int k = 0; k < 3; k++) {
                    if (tr[k] >= sm.vertex_count) { ok = false; break; }
                    const u8 *v = vb + (size_t)(sm.vertex_first + tr[k]) * m->vertex_stride;
                    const u16 *uv = (const u16 *)(v + 12);
                    const float u = half_to_float(uv[0]) * mat.uv_scale[0] + mat.uv_offset[0];
                    const float w = half_to_float(uv[1]) * mat.uv_scale[1] + mat.uv_offset[1];
                    if (!std::isfinite(u) || !std::isfinite(w)) { ok = false; break; }
                    u0 = std::min(u0, u); u1 = std::max(u1, u); v0 = std::min(v0, w); v1 = std::max(v1, w);
                    va = std::min(va, v[16 + 3] / 255.f);
                }
                if (!ok) break;
                const float op = va * mat_alpha;
                if (op * 255.f <= (float)need) { ok = false; break; }
                // texel alpha a passes when a * op > need (both in 0..255 units)
                const int stop = (int)std::floor(need / op);
                if (atsolid_min_alpha(*t, u0, u1, v0, v1, stop) <= stop) ok = false;
                (*tris_tested)++;
            }
            if (!ok) break;
        }
        if (!ok) cand &= ~(1u << mi);
    }
    return cand & used;
}

static int atsolid_scan(Viewer &vw, const std::vector<PakView *> &mesh_paks, const std::string &out) {
    std::map<u64, OskAtSolidEntry> ents;
    u64 meshes = 0, tested = 0, tris = 0, mats_total = 0, at_mats = 0;
    // later paks override earlier ones (the runtime mounts meshes_lodblk.osk after meshes.osk)
    std::map<u64, std::pair<const PakView *, const OskPakEntry *>> win;
    for (const PakView *pv : mesh_paks)
        for (u32 i = 0; i < pv->count(); i++) {
            const OskPakEntry *e = pv->entry(i);
            if (e->type == OSK_ASSET_MESH) win[e->key] = {pv, e};
        }
    auto t0 = std::chrono::steady_clock::now();
    for (auto &[key, pe] : win) {
        const OskPakEntry *e = pe.second;
        const OskMeshHeader *m = (const OskMeshHeader *)pe.first->data(e);
        meshes++;
        if (e->size < sizeof *m || m->magic != OSK_MESH_MAGIC) continue;
        const OskMaterial *mats = (const OskMaterial *)((const u8 *)m + m->material_offset);
        bool any = false;
        for (u32 i = 0; i < m->material_count; i++)
            if (mats[i].flags & OSK_MAT_ALPHA_TEST) { at_mats++; any = true; }
        if (!any) continue;
        tested++;
        const u32 mask = atsolid_mesh(vw, m, e->size, &tris);
        if (vw.texcache.size() > 384) vw.texcache.clear(); // bounded decode cache (RGBA8 full chains)
        if (!mask) continue;
        OskAtSolidEntry a{};
        a.mesh_key = key;
        a.src_offset = e->offset;
        a.src_size = e->size;
        a.material_mask = mask;
        ents[key] = a;
        mats_total += (u64)__builtin_popcount(mask);
        if (ents.size() <= 40 || (ents.size() % 200) == 0)
            std::printf("atsolid: %016llx mask %08x  %s\n", (unsigned long long)key, mask, pe.first->name(e));
    }
    std::vector<u8> blob(sizeof(OskAtSolidHeader) + ents.size() * sizeof(OskAtSolidEntry));
    OskAtSolidHeader h{};
    h.magic = OSK_ATSOLID_MAGIC;
    h.version = OSK_ATSOLID_VERSION;
    h.header_size = sizeof h;
    h.entry_count = (u32)ents.size();
    h.entry_offset = sizeof h;
    h.materials = (u32)mats_total;
    std::memcpy(blob.data(), &h, sizeof h);
    size_t o = sizeof h;
    for (auto &[k, a] : ents) { std::memcpy(blob.data() + o, &a, sizeof a); o += sizeof a; }
    osk::PakWriter w;
    if (!w.open(out) || !w.add(osk_synth_key(OSK_ASSET_ATSOLID, 0, 0, 0), OSK_ASSET_ATSOLID, blob.data(), blob.size(), "atsolid") ||
        !w.finish()) {
        std::fprintf(stderr, "atsolid: cannot write %s\n", out.c_str());
        return 1;
    }
    double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("atsolid: %llu meshes, %llu with alpha-tested materials (%llu materials), %llu triangles tested; %zu meshes "
                "/ %llu materials never discard -> %s (%zu bytes, %.1f s)\n",
                (unsigned long long)meshes, (unsigned long long)tested, (unsigned long long)at_mats,
                (unsigned long long)tris, ents.size(), (unsigned long long)mats_total, out.c_str(), blob.size(), s);
    return 0;
}
