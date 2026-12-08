#include "textail_build.h"

#include "pak_read.h"

#include <osk/pak.h>
#include <osk/texture.h>

#include <algorithm>
#include <cstring>
#include <unordered_set>

namespace oska {

static u64 level_bytes(u32 fmt, u32 w, u32 h) {
    switch (fmt) {
    case OSK_TEX_UBC1: case OSK_TEX_UBC4: return (u64)((w + 3) / 4) * ((h + 3) / 4) * 8;
    case OSK_TEX_UBC2: case OSK_TEX_UBC3: case OSK_TEX_UBC5: return (u64)((w + 3) / 4) * ((h + 3) / 4) * 16;
    case OSK_TEX_RGBA8: return (u64)w * h * 4;
    case OSK_TEX_RGB565: return (u64)w * h * 2;
    case OSK_TEX_L8: return (u64)w * h;
    default: return 0;
    }
}

// 1 when every level k of the chain satisfies data_size - mip_offset[k] == sum of standard level sizes k..
static bool chain_ok(const OskTextureHeader &h) {
    u64 tail = 0;
    for (int k = (int)h.mip_count - 1; k >= 0; k--) {
        u32 w = std::max(1u, (u32)h.width >> k), hh = std::max(1u, (u32)h.height >> k);
        u64 b = level_bytes(h.format, w, hh);
        if (!b) return false;
        tail += b;
        if ((u64)h.data_size - (k ? h.mip_offset[k] : 0) != tail) return false;
    }
    return true;
}

bool build_tex_tails(const std::vector<std::string> &paks, u32 max_dim, std::vector<u8> &out, TexTailReport *rep,
                     std::string *err) {
    TexTailReport r;
    if (!max_dim) max_dim = OSK_TEXTAIL_DEFAULT_MAX_DIM;
    std::vector<OskTexTailEntry> ents;
    std::vector<u8> data;
    std::unordered_set<u64> seen;
    std::vector<u8> payload;
    for (const std::string &path : paks) {
        PakReader pr;
        if (!pr.open(path, err)) return false;
        for (const OskPakEntry &e : pr.entries()) {
            if (e.type != OSK_ASSET_TEXTURE) continue;
            if (!seen.insert(e.key).second) { r.duplicates++; continue; }
            r.textures++;
            if (!pr.read(e.key, payload, err)) return false;
            if (payload.size() < sizeof(OskTextureHeader)) { r.skipped_bad++; continue; }
            OskTextureHeader h;
            std::memcpy(&h, payload.data(), sizeof h);
            if (h.magic != OSK_TEXTURE_MAGIC || h.version != OSK_TEXTURE_VERSION || !h.mip_count ||
                h.mip_count > OSK_TEXTURE_MAX_MIPS || (u64)h.data_offset + h.data_size > payload.size()) {
                r.skipped_bad++;
                continue;
            }
            if (h.flags & OSK_TEXF_CUBE) { r.skipped_cube++; continue; }
            // LOD class = distant terrain tiles and LOD/tree-billboard ATLASES: a 16x16 mip of an atlas is a wrong
            // colour per object and loses the billboard alpha cutouts (solid light quads on the horizon, EMULATOR
            // capture 2026-12-08). They load whole through the normal gated path instead.
            if (h.tex_class == OSK_TEXCLASS_LOD) { r.skipped_lod++; continue; }
            u32 k = 0;
            while (k < h.mip_count && (((u32)h.width >> k) > max_dim || ((u32)h.height >> k) > max_dim)) k++;
            if (k >= h.mip_count) { r.skipped_big++; continue; }
            u32 off = k ? h.mip_offset[k] : 0;
            if (off >= h.data_size) { r.skipped_bad++; continue; }
            OskTexTailEntry t{};
            t.key = e.key;
            t.src_offset = e.offset;
            t.src_size = e.size;
            t.tail_offset = (u32)data.size();
            t.tail_size = h.data_size - off;
            t.full_data_size = h.data_size;
            t.width = h.width;
            t.height = h.height;
            t.flags = h.flags;
            t.mip_count = h.mip_count;
            t.format = h.format;
            t.layout = h.layout;
            t.tex_class = h.tex_class;
            t.first_mip = (u8)k;
            t.src_data_offset = h.data_offset;
            if (chain_ok(h)) { t.tail_flags |= OSK_TEXTAIL_F_CHAIN_OK; r.chain_ok++; }
            const u8 *src = payload.data() + h.data_offset + off;
            data.insert(data.end(), src, src + t.tail_size);
            while (data.size() & 15) data.push_back(0); // keep each tail 16-byte aligned inside the blob
            ents.push_back(t);
            r.tails++;
            r.complete += k == 0;
            r.tail_bytes += t.tail_size;
        }
    }
    std::sort(ents.begin(), ents.end(), [](const OskTexTailEntry &a, const OskTexTailEntry &b) { return a.key < b.key; });
    OskTexTailHeader hd{};
    hd.magic = OSK_TEXTAIL_MAGIC;
    hd.version = OSK_TEXTAIL_VERSION;
    hd.header_size = sizeof hd;
    hd.entry_count = (u32)ents.size();
    hd.entry_offset = sizeof hd;
    hd.data_offset = (u32)(sizeof hd + ents.size() * sizeof(OskTexTailEntry));
    hd.data_offset = (hd.data_offset + 15u) & ~15u;
    hd.data_size = (u32)data.size();
    hd.max_dim = max_dim;
    hd.source_count = (u32)paks.size();
    out.assign(hd.data_offset + data.size(), 0);
    std::memcpy(out.data(), &hd, sizeof hd);
    if (!ents.empty()) std::memcpy(out.data() + hd.entry_offset, ents.data(), ents.size() * sizeof(OskTexTailEntry));
    if (!data.empty()) std::memcpy(out.data() + hd.data_offset, data.data(), data.size());
    if (rep) *rep = r;
    return true;
}

}  // namespace oska
