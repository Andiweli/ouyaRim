/* DDS -> OSKT.
 *
 * GXM layout implemented (found by reading vitaGL, ~/OpenSK-Vita-refs/vitaGL/source; the code here is our own):
 *  - utils/gpu_utils.c gpu_alloc_compressed_texture(): POT UBC uploads are a plain
 *    sceGxmTransferCopy(w/4, h/4, RAW64 (UBC1/UBC4) or RAW128 (UBC2/3/5), LINEAR -> SWIZZLED), i.e. a
 *    UBC level is swizzled EXACTLY like an uncompressed (w/4) x (h/4) texture whose texel is one
 *    8- or 16-byte block.
 *  - utils/gpu_utils.c dxt_compress() writes blocks directly in that order: Morton code d over the
 *    max(bw,bh)^2 square, x_block = odd bits of d, y_block = even bits of d, skipping codes outside
 *    the bw x bh rectangle. utils/texture_swizzler.cpp SwizzleTexData1x1 is the same rule (x twiddle
 *    mask 0xAAAAAAAA, y twiddle mask 0x55555555, bits above min(w,h)^2 carry linearly). For a
 *    non-square grid this equals: index = ((major >> k) << 2k) | morton(x & (m-1), y & (m-1)),
 *    m = min(bw,bh), k = log2 m, major = coordinate along the longer side.
 *  - Mip chain (gpu_get_compressed_mipchain_size): levels tightly packed, largest first, no per-level
 *    alignment; level i is max(1, w>>i) x max(1, h>>i) texels, stored as max(1, ceil(w_i/4)) x
 *    max(1, ceil(h_i/4)) blocks (so 2x2 and 1x1 levels are one full block each).
 *  - Consequence: every level's bytes depend only on its own size, so the chain for a texture whose
 *    base is level k is byte-identical to the tail [mip_offset[k], data_size) -> mip-tail streaming
 *    works by construction (still to be confirmed on hardware/Vita3K by the renderer agent).
 *  - Uncompressed RGBA8 POT: same Morton rule per texel, tight levels.
 *  - Non-POT: LINEAR layout, one level only, rows padded to a multiple of 8 texels (vitaGL VGL_ALIGN(w, 8)
 *    stride for linear textures; for UBC the row pitch is ceil(ALIGN(w,8)/4) blocks).
 */
#include "texture.h"

#include "dds.h"
#include "util.h"

#include <algorithm>
#include <cstring>

namespace oska {

static bool is_pot(u32 v) { return v && !(v & (v - 1)); }
static u32 ilog2(u32 v) { return 31 - (u32)__builtin_clz(v); }

static u32 part1by1(u32 x) {
    x &= 0x0000ffff;
    x = (x ^ (x << 8)) & 0x00ff00ff;
    x = (x ^ (x << 4)) & 0x0f0f0f0f;
    x = (x ^ (x << 2)) & 0x33333333;
    x = (x ^ (x << 1)) & 0x55555555;
    return x;
}

u32 gxm_swizzle_index(u32 x, u32 y, u32 w, u32 h) {
    u32 m = std::min(w, h);
    u32 k = ilog2(m);
    u32 morton = (part1by1(x & (m - 1)) << 1) | part1by1(y & (m - 1));
    u32 major = (w > h) ? (x >> k) : (y >> k);
    return (major << (2 * k)) | morton;
}

void gxm_swizzle(const u8 *src, u8 *dst, u32 eb, u32 w, u32 h) {
    for (u32 y = 0; y < h; y++)
        for (u32 x = 0; x < w; x++)
            std::memcpy(dst + (size_t)gxm_swizzle_index(x, y, w, h) * eb, src + ((size_t)y * w + x) * eb, eb);
}

void gxm_unswizzle(const u8 *src, u8 *dst, u32 eb, u32 w, u32 h) {
    for (u32 y = 0; y < h; y++)
        for (u32 x = 0; x < w; x++)
            std::memcpy(dst + ((size_t)y * w + x) * eb, src + (size_t)gxm_swizzle_index(x, y, w, h) * eb, eb);
}

static u32 fmt_block_bytes(u32 f) {
    switch (f) {
    case OSK_TEX_UBC1:
    case OSK_TEX_UBC4: return 8;
    case OSK_TEX_UBC2:
    case OSK_TEX_UBC3:
    case OSK_TEX_UBC5: return 16;
    default: return 0;
    }
}

u32 osk_tex_level_size(u32 format, u32 layout, u32 w, u32 h) {
    u32 bb = fmt_block_bytes(format);
    if (layout == OSK_TEX_LAYOUT_LINEAR) w = OSK_ALIGN_UP(w, 8u);
    if (bb) return std::max(1u, (w + 3) / 4) * std::max(1u, (h + 3) / 4) * bb;
    return w * h * 4;
}

OskTexClass tex_class_for_path(const std::string &p) {
    auto has = [&](const char *s) { return p.find(s) != std::string::npos; };
    if (has("textures/interface/")) return OSK_TEXCLASS_UI;
    if (ends_with(p, "_n.dds") || ends_with(p, "_msn.dds")) return OSK_TEXCLASS_NORMAL;
    if (starts_with(p, "textures/terrain/") || starts_with(p, "textures/lod/") || has("/lod/") ||
        has("lod.dds") || has("_lod"))
        return OSK_TEXCLASS_LOD;
    if (starts_with(p, "textures/actors/") || starts_with(p, "textures/characters/") ||
        starts_with(p, "textures/weapons/") || starts_with(p, "textures/armor/") || has("/faces/") ||
        has("facegen"))
        return OSK_TEXCLASS_HERO;
    if (starts_with(p, "textures/landscape/trees/") || starts_with(p, "textures/plants/") ||
        starts_with(p, "textures/trees/"))
        return OSK_TEXCLASS_FOLIAGE;
    if (starts_with(p, "textures/landscape/")) return OSK_TEXCLASS_TERRAIN;
    if (starts_with(p, "textures/architecture/") || starts_with(p, "textures/dungeons/")) return OSK_TEXCLASS_ARCH;
    return OSK_TEXCLASS_DEFAULT;
}

const char *tex_class_name(u32 c) {
    static const char *n[] = {"default", "hero", "arch", "terrain", "foliage", "lod", "ui", "normal"};
    return c < 8 ? n[c] : "?";
}

bool is_lod_objects_atlas(const std::string &p) {
    // textures/terrain/<ws>/objects/<ws>.objects.dds and its _n
    if (!starts_with(p, "textures/terrain/") || p.find("/objects/") == std::string::npos) return false;
    size_t s = p.find_last_of('/');
    std::string f = p.substr(s + 1);
    return f.find(".objects.dds") != std::string::npos || f.find(".objects_n.dds") != std::string::npos;
}

bool is_tree_lod_atlas(const std::string &p) {
    return starts_with(p, "textures/terrain/") && p.find("/trees/") != std::string::npos && ends_with(p, "treelod.dds");
}

u32 tex_cap_for(const std::string &p, OskTexClass c, const TexOptions &o) {
    if (is_lod_objects_atlas(p)) return o.lod_objects_atlas_cap;
    if (is_tree_lod_atlas(p)) return o.tree_lod_atlas_cap;
    if (c == OSK_TEXCLASS_LOD && starts_with(p, "textures/lod/")) return o.lod_atlas_cap;
    return o.cap[c];
}

static bool bc1_has_alpha(const std::vector<u8> &d) {
    for (size_t i = 0; i + 8 <= d.size(); i += 8) {
        u16 c0 = (u16)(d[i] | (d[i + 1] << 8)), c1 = (u16)(d[i + 2] | (d[i + 3] << 8));
        if (c0 > c1) continue;
        u32 idx = (u32)d[i + 4] | ((u32)d[i + 5] << 8) | ((u32)d[i + 6] << 16) | ((u32)d[i + 7] << 24);
        for (int t = 0; t < 16; t++)
            if (((idx >> (2 * t)) & 3) == 3) return true;
    }
    return false;
}

static DdsLevel box_down(const DdsLevel &s) {
    DdsLevel d;
    d.width = std::max(1u, s.width / 2);
    d.height = std::max(1u, s.height / 2);
    d.data.resize((size_t)d.width * d.height * 4);
    for (u32 y = 0; y < d.height; y++)
        for (u32 x = 0; x < d.width; x++)
            for (int c = 0; c < 4; c++) {
                u32 sum = 0, n = 0;
                for (u32 dy = 0; dy < 2; dy++)
                    for (u32 dx = 0; dx < 2; dx++) {
                        u32 sx = std::min(s.width - 1, x * 2 + dx), sy = std::min(s.height - 1, y * 2 + dy);
                        sum += s.data[((size_t)sy * s.width + sx) * 4 + c];
                        n++;
                    }
                d.data[((size_t)y * d.width + x) * 4 + c] = (u8)((sum + n / 2) / n);
            }
    return d;
}

bool convert_dds(const u8 *data, size_t size, const std::string &path, const TexOptions &opt, TexResult &out,
                 std::string &err) {
    DdsImage img;
    if (!dds_parse(data, size, img, err)) return false;
    out = TexResult();
    out.src_format = img.src_format;
    out.src_mips = img.mip_count;
    OskTexClass cls = tex_class_for_path(path);
    u32 cap = tex_cap_for(path, cls, opt);
    u32 tf;
    switch (img.format) {
    case DdsFormat::BC1: tf = OSK_TEX_UBC1; break;
    case DdsFormat::BC2: tf = OSK_TEX_UBC2; break;
    case DdsFormat::BC3: tf = OSK_TEX_UBC3; break;
    case DdsFormat::BC4: tf = OSK_TEX_UBC4; break;
    case DdsFormat::BC5: tf = OSK_TEX_UBC5; break;
    case DdsFormat::RGBA8: tf = OSK_TEX_RGBA8; break;
    default: err = "unsupported format"; return false;
    }
    bool pot = is_pot(img.width) && is_pot(img.height);
    out.npot = !pot;
    u32 layout = pot ? OSK_TEX_LAYOUT_SWIZZLED : OSK_TEX_LAYOUT_LINEAR;

    // Uncompressed POT without a full chain: generate one (box filter) so the cap can be honoured.
    if (tf == OSK_TEX_RGBA8 && pot && opt.generate_rgba_mips) {
        for (auto &face : img.faces)
            while (face.back().width > 1 || face.back().height > 1) face.push_back(box_down(face.back()));
        img.mip_count = (u32)img.faces[0].size();
    }

    // Drop top mips until level-0 fits the class cap.
    u32 first = 0;
    if (cap)
        while (first + 1 < img.mip_count &&
               (std::max(1u, img.width >> first) > cap || std::max(1u, img.height >> first) > cap))
            first++;
    if (cap && (std::max(1u, img.width >> first) > cap || std::max(1u, img.height >> first) > cap)) {
        out.over_cap = true;
        out.warnings.push_back(fmt("over cap %u: no mips to drop", cap));
    }
    out.dropped_mips = first;
    u32 levels = img.mip_count - first;
    if (!pot) {
        levels = 1;  // linear NPOT: single level (see header comment)
        out.warnings.push_back("npot: linear layout, mip chain dropped");
    }
    levels = std::min<u32>(levels, OSK_TEXTURE_MAX_MIPS);
    u32 w0 = std::max(1u, img.width >> first), h0 = std::max(1u, img.height >> first);

    OskTextureHeader &h = out.hdr;
    h = OskTextureHeader{};
    h.magic = OSK_TEXTURE_MAGIC;
    h.version = OSK_TEXTURE_VERSION;
    h.width = (u16)w0;
    h.height = (u16)h0;
    h.mip_count = (u8)levels;
    h.format = (u8)tf;
    h.layout = (u8)layout;
    h.tex_class = (u8)cls;
    h.src_width = (u16)std::min<u32>(img.width, 65535);
    h.src_height = (u16)std::min<u32>(img.height, 65535);
    h.data_offset = 128;
    u32 off = 0;
    for (u32 l = 0; l < levels; l++) {
        h.mip_offset[l] = off;
        off += osk_tex_level_size(tf, layout, std::max(1u, w0 >> l), std::max(1u, h0 >> l));
    }
    h.face_size = off;
    u32 faces = (u32)img.faces.size();
    h.data_size = off * faces;
    bool alpha = img.has_alpha;
    if (tf == OSK_TEX_UBC1) alpha = bc1_has_alpha(img.faces[0][first].data);
    if (tf == OSK_TEX_RGBA8 && alpha) {
        alpha = false;
        auto &d = img.faces[0][first].data;
        for (size_t i = 3; i < d.size(); i += 4)
            if (d[i] != 255) { alpha = true; break; }
    }
    h.flags = (u16)((img.cube ? OSK_TEXF_CUBE : 0) | (cls == OSK_TEXCLASS_NORMAL ? OSK_TEXF_NORMAL_MAP : 0) |
                    (alpha ? OSK_TEXF_HAS_ALPHA : 0));

    out.payload.assign(128 + h.data_size, 0);
    u32 eb = fmt_block_bytes(tf);
    for (u32 f = 0; f < faces; f++) {
        u8 *fbase = out.payload.data() + 128 + (size_t)f * h.face_size;
        for (u32 l = 0; l < levels; l++) {
            const DdsLevel &src = img.faces[f][first + l];
            u8 *dst = fbase + h.mip_offset[l];
            u32 lw = src.width, lh = src.height;
            if (layout == OSK_TEX_LAYOUT_SWIZZLED) {
                if (eb) gxm_swizzle(src.data.data(), dst, eb, std::max(1u, (lw + 3) / 4), std::max(1u, (lh + 3) / 4));
                else gxm_swizzle(src.data.data(), dst, 4, lw, lh);
            } else {
                // linear: copy rows into the padded pitch
                u32 rows = eb ? std::max(1u, (lh + 3) / 4) : lh;
                u32 src_pitch = eb ? std::max(1u, (lw + 3) / 4) * eb : lw * 4;
                u32 dst_pitch = eb ? std::max(1u, (OSK_ALIGN_UP(lw, 8u) + 3) / 4) * eb : OSK_ALIGN_UP(lw, 8u) * 4;
                for (u32 r = 0; r < rows; r++)
                    std::memcpy(dst + (size_t)r * dst_pitch, src.data.data() + (size_t)r * src_pitch, src_pitch);
            }
        }
    }
    std::memcpy(out.payload.data(), &h, sizeof h);
    return true;
}

}  // namespace oska
