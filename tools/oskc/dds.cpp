#include "dds.h"

#include "util.h"

#include <algorithm>
#include <cstring>

namespace oska {

namespace {
enum : u32 {
    DDPF_ALPHAPIXELS = 0x1,
    DDPF_ALPHA = 0x2,
    DDPF_FOURCC = 0x4,
    DDPF_RGB = 0x40,
    DDPF_LUMINANCE = 0x20000,
    DDSCAPS2_CUBEMAP = 0x200,
    DDSD_MIPMAPCOUNT = 0x20000,
};

int mask_shift(u32 m) { return m ? __builtin_ctz(m) : 0; }
int mask_bits(u32 m) { return m ? __builtin_popcount(m) : 0; }
u8 extract(u32 px, u32 m) {
    if (!m) return 0;
    u32 v = (px & m) >> mask_shift(m);
    int b = mask_bits(m);
    if (b >= 8) return (u8)(v >> (b - 8));
    u32 maxv = (1u << b) - 1;
    return (u8)((v * 255 + maxv / 2) / maxv);
}
}  // namespace

u32 dds_block_bytes(DdsFormat f) {
    switch (f) {
    case DdsFormat::BC1:
    case DdsFormat::BC4: return 8;
    case DdsFormat::BC2:
    case DdsFormat::BC3:
    case DdsFormat::BC5: return 16;
    default: return 0;
    }
}

size_t dds_level_size(DdsFormat f, u32 w, u32 h) {
    if (u32 bb = dds_block_bytes(f)) return (size_t)std::max(1u, (w + 3) / 4) * std::max(1u, (h + 3) / 4) * bb;
    return (size_t)w * h * 4;
}

bool dds_parse(const u8 *data, size_t size, DdsImage &out, std::string &err) {
    try {
        Reader r(data, size);
        if (r.u32_() != OSK_FOURCC('D', 'D', 'S', ' ')) throw ParseError("bad DDS magic");
        if (r.u32_() != 124) throw ParseError("bad DDS header size");
        u32 flags = r.u32_();
        u32 h = r.u32_(), w = r.u32_();
        r.u32_();  // pitch
        r.u32_();  // depth
        u32 mips = r.u32_();
        r.skip(44);
        r.u32_();  // pf size
        u32 pf_flags = r.u32_();
        u32 fourcc = r.u32_();
        u32 bits = r.u32_();
        u32 rm = r.u32_(), gm = r.u32_(), bm = r.u32_(), am = r.u32_();
        r.u32_();  // caps
        u32 caps2 = r.u32_();
        r.skip(12);
        if (!w || !h || w > 16384 || h > 16384) throw ParseError("bad DDS dimensions");
        if (!(flags & DDSD_MIPMAPCOUNT) || mips == 0) mips = 1;
        u32 max_mips = 1;
        while ((std::max(w, h) >> max_mips) > 0) max_mips++;
        mips = std::min(mips, max_mips);
        out = DdsImage();
        out.width = w;
        out.height = h;
        out.mip_count = mips;
        out.cube = (caps2 & DDSCAPS2_CUBEMAP) != 0;
        bool raw_rgb = false;
        if (pf_flags & DDPF_FOURCC) {
            switch (fourcc) {
            case OSK_FOURCC('D', 'X', 'T', '1'): out.format = DdsFormat::BC1; out.src_format = "DXT1"; break;
            case OSK_FOURCC('D', 'X', 'T', '2'):
            case OSK_FOURCC('D', 'X', 'T', '3'): out.format = DdsFormat::BC2; out.src_format = "DXT3"; out.has_alpha = true; break;
            case OSK_FOURCC('D', 'X', 'T', '4'):
            case OSK_FOURCC('D', 'X', 'T', '5'): out.format = DdsFormat::BC3; out.src_format = "DXT5"; out.has_alpha = true; break;
            case OSK_FOURCC('A', 'T', 'I', '1'):
            case OSK_FOURCC('B', 'C', '4', 'U'): out.format = DdsFormat::BC4; out.src_format = "BC4"; break;
            case OSK_FOURCC('A', 'T', 'I', '2'):
            case OSK_FOURCC('B', 'C', '5', 'U'): out.format = DdsFormat::BC5; out.src_format = "BC5"; break;
            case OSK_FOURCC('D', 'X', '1', '0'): {
                u32 dxgi = r.u32_();
                r.skip(16);
                switch (dxgi) {
                case 71: case 72: out.format = DdsFormat::BC1; out.src_format = "BC1"; break;
                case 74: case 75: out.format = DdsFormat::BC2; out.src_format = "BC2"; out.has_alpha = true; break;
                case 77: case 78: out.format = DdsFormat::BC3; out.src_format = "BC3"; out.has_alpha = true; break;
                case 80: out.format = DdsFormat::BC4; out.src_format = "BC4"; break;
                case 83: out.format = DdsFormat::BC5; out.src_format = "BC5"; break;
                case 28: case 29:
                    raw_rgb = true; bits = 32; rm = 0xFF; gm = 0xFF00; bm = 0xFF0000; am = 0xFF000000u;
                    out.src_format = "R8G8B8A8"; break;
                default: throw ParseError("unsupported DXGI format " + std::to_string(dxgi));
                }
                break;
            }
            default: {
                char cc[5] = {(char)(fourcc & 0xFF), (char)((fourcc >> 8) & 0xFF), (char)((fourcc >> 16) & 0xFF),
                              (char)(fourcc >> 24), 0};
                throw ParseError(std::string("unsupported FourCC ") + cc);
            }
            }
        } else if (pf_flags & (DDPF_RGB | DDPF_LUMINANCE | DDPF_ALPHA)) {
            raw_rgb = true;
            if (!(pf_flags & (DDPF_ALPHAPIXELS | DDPF_ALPHA))) am = 0;
            out.src_format = fmt("RGB%u r%08x g%08x b%08x a%08x", bits, rm, gm, bm, am);
        } else {
            throw ParseError("unsupported pixel format flags " + std::to_string(pf_flags));
        }
        if (raw_rgb) {
            if (bits != 8 && bits != 16 && bits != 24 && bits != 32) throw ParseError("unsupported bit count");
            out.format = DdsFormat::RGBA8;
            out.has_alpha = am != 0;
        }
        u32 faces = out.cube ? 6 : 1;
        out.faces.resize(faces);
        for (u32 f = 0; f < faces; f++) {
            for (u32 l = 0; l < mips; l++) {
                DdsLevel lv;
                lv.width = std::max(1u, w >> l);
                lv.height = std::max(1u, h >> l);
                if (!raw_rgb) {
                    size_t n = dds_level_size(out.format, lv.width, lv.height);
                    if (l > 0 && !out.cube && r.left() < n) { out.mip_count = l; break; }  // truncated chain
                    r.need(n);
                    lv.data.assign(r.ptr(), r.ptr() + n);
                    r.skip(n);
                } else {
                    u32 bpp = bits / 8;
                    size_t n = (size_t)lv.width * lv.height * bpp;
                    r.need(n);
                    const u8 *s = r.ptr();
                    lv.data.resize((size_t)lv.width * lv.height * 4);
                    bool lum = (pf_flags & DDPF_LUMINANCE) != 0;
                    for (size_t i = 0; i < (size_t)lv.width * lv.height; i++) {
                        u32 px = 0;
                        std::memcpy(&px, s + i * bpp, bpp);
                        u8 *d = &lv.data[i * 4];
                        if (lum) {
                            u8 L = extract(px, rm ? rm : 0xFF);
                            d[0] = d[1] = d[2] = L;
                        } else {
                            d[0] = extract(px, rm);
                            d[1] = extract(px, gm);
                            d[2] = extract(px, bm);
                        }
                        d[3] = am ? extract(px, am) : 255;
                        if ((pf_flags & DDPF_ALPHA) && !(pf_flags & (DDPF_RGB | DDPF_LUMINANCE))) d[0] = d[1] = d[2] = 255;
                    }
                    r.skip(n);
                }
                out.faces[f].push_back(std::move(lv));
            }
        }
    } catch (const std::exception &e) {
        err = e.what();
        return false;
    }
    return true;
}

}  // namespace oska
