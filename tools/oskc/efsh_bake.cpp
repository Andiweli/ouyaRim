#include "efsh_bake.h"

#include "bc_codec.h"
#include "dds.h"
#include "texture.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace oska {
namespace {
struct Image { u32 w = 0, h = 0; std::vector<u8> px; };

bool load(const BsaSet &bsa, const std::string &path, Image &o, std::string &err) {
    std::vector<u8> bytes;
    DdsImage img;
    if (!bsa.extract(path, bytes, &err) || !dds_parse(bytes.data(), bytes.size(), img, err)) return false;
    if (img.faces.empty() || img.faces[0].empty()) { err = "empty"; return false; }
    const DdsLevel &l = img.faces[0][0];
    o.w = l.width, o.h = l.height;
    o.px.resize((size_t)o.w * o.h * 4);
    const int fmt = img.format == DdsFormat::BC1 ? 1 : img.format == DdsFormat::BC2 ? 2 : img.format == DdsFormat::BC3 ? 3 : 0;
    if (fmt) bc_decode_image(fmt, l.data.data(), o.w, o.h, o.px.data());
    else if (img.format == DdsFormat::RGBA8) std::memcpy(o.px.data(), l.data.data(), o.px.size());
    else { err = "format not handled"; return false; }
    return true;
}
// Bilinear at (x, y) in pixels (centres at .5), kept inside [x0, x1) x [y0, y1).
void sample(const Image &m, f32 x, f32 y, u32 x0, u32 y0, u32 x1, u32 y1, f32 out[4]) {
    x -= 0.5f, y -= 0.5f;
    const f32 fx = std::floor(x), fy = std::floor(y), kx = x - fx, ky = y - fy;
    auto at = [&](int i, int j) {
        i = std::clamp(i, (int)x0, (int)x1 - 1), j = std::clamp(j, (int)y0, (int)y1 - 1);
        return &m.px[((size_t)j * m.w + (size_t)i) * 4];
    };
    const u8 *a = at((int)fx, (int)fy), *b = at((int)fx + 1, (int)fy), *c = at((int)fx, (int)fy + 1), *d = at((int)fx + 1, (int)fy + 1);
    for (int k = 0; k < 4; k++)
        out[k] = ((a[k] * (1 - kx) + b[k] * kx) * (1 - ky) + (c[k] * (1 - kx) + d[k] * kx) * ky) * (1.f / 255.f);
}
void palette(const Image &p, f32 u, f32 v, f32 out[4]) { sample(p, u * p.w, v * p.h, 0, 0, p.w, p.h, out); }

void bc3_block(const u8 px[16][4], u8 out[16]) {
    u8 lo = 255, hi = 0;
    for (int i = 0; i < 16; i++) lo = std::min(lo, px[i][3]), hi = std::max(hi, px[i][3]);
    u64 bits = 0;
    if (hi > lo)
        for (int i = 0; i < 16; i++) {
            const int s = ((px[i][3] - lo) * 7 * 2 + (hi - lo)) / ((hi - lo) * 2); // 0 = lo .. 7 = hi
            const u64 code = s == 7 ? 0 : s == 0 ? 1 : (u64)(8 - s);
            bits |= code << (3 * i);
        }
    out[0] = hi, out[1] = lo;
    for (int k = 0; k < 6; k++) out[2 + k] = (u8)(bits >> (8 * k));
    u8 rgb[16][4];
    std::memcpy(rgb, px, sizeof rgb);
    int seen = 0;
    f32 mean[3] = {0, 0, 0}; // what cannot be seen takes the colour of what can
    for (int i = 0; i < 16; i++) if (px[i][3] > 2) { seen++; for (int k = 0; k < 3; k++) mean[k] += px[i][k]; }
    if (seen) for (int i = 0; i < 16; i++) if (px[i][3] <= 2) for (int k = 0; k < 3; k++) rgb[i][k] = (u8)(mean[k] / seen);
    bc1_encode_block(rgb, out + 8);
}
void put32(std::vector<u8> &v, u32 x) { for (int k = 0; k < 4; k++) v.push_back((u8)(x >> (8 * k))); }
} // namespace

bool bake_efsh(const BsaSet &textures, const OskRecEfsh &e, const std::string &tex, const std::string &pal, EfshBake &out, std::string &err) {
    const OskRecEfshData &d = e.d;
    out.key = osk_efsh_bake_key(&e);
    Image t, p;
    if (!out.key || !load(textures, tex, t, err) || !load(textures, pal, p, err)) return false;
    const u32 T = OSK_EFSH_BAKE_TILE, G = OSK_EFSH_BAKE_GRID, S = T * G;
    const u32 nu = d.tex_count_u ? d.tex_count_u : 1u, nv = d.tex_count_v ? d.tex_count_v : 1u;
    const f32 scale = d.color_scale > 0.f ? d.color_scale : 1.f;
    std::vector<u8> px((size_t)S * S * 4);
    for (u32 n = 0; n < G * G; n++) {
        const u32 variant = n / OSK_EFSH_BAKE_AGES, age = n % OSK_EFSH_BAKE_AGES;
        const f32 x = ((f32)age + 0.5f) / (f32)OSK_EFSH_BAKE_AGES;
        f32 look[4];
        osk_efsh_rgba(&d, x, look);
        const u32 f = osk_efsh_bake_frame(&d, variant, x), fu = f % nu, fv = f / nu % nv;
        const f32 x0 = (f32)(fu * t.w) / nu, x1 = (f32)((fu + 1) * t.w) / nu, y0 = (f32)(fv * t.h) / nv, y1 = (f32)((fv + 1) * t.h) / nv;
        const u32 over = std::max(1u, (u32)std::lround((x1 - x0) / T)); // a bigger frame: the mean of what falls on each pixel
        for (u32 j = 0; j < T; j++)
            for (u32 i = 0; i < T; i++) {
                f32 sum[4] = {0, 0, 0, 0};
                for (u32 sj = 0; sj < over; sj++)
                    for (u32 si = 0; si < over; si++) {
                        f32 b[4], c[4];
                        sample(t, x0 + (x1 - x0) * ((f32)i + ((f32)si + 0.5f) / over) / T, y0 + (y1 - y0) * ((f32)j + ((f32)sj + 0.5f) / over) / T,
                               (u32)x0, (u32)y0, (u32)x1, (u32)y1, b);
                        if (d.flags & OSK_EFSH_F_PARTICLE_GRAY_COLOR) palette(p, b[1], look[0], c);
                        else for (int k = 0; k < 3; k++) c[k] = b[k] * look[k];
                        f32 a = b[3] * look[3], pa[4], most = 1.f;
                        if (d.flags & OSK_EFSH_F_PARTICLE_GRAY_ALPHA) palette(p, b[3], look[3], pa), a = pa[3];
                        for (int k = 0; k < 3; k++) c[k] *= scale, most = std::max(most, c[k]);
                        a = std::min(1.f, a * most); // brighter than white covers more (inc_effect2_pal_frag.cg)
                        for (int k = 0; k < 3; k++) sum[k] += c[k] / most * a;
                        sum[3] += a;
                    }
                u8 *q = &px[((size_t)((n / G) * T + j) * S + (n % G) * T + i) * 4];
                for (int k = 0; k < 3; k++) q[k] = (u8)std::lround(std::clamp(sum[3] > 0.f ? sum[k] / sum[3] : 0.f, 0.f, 1.f) * 255.f);
                q[3] = (u8)std::lround(std::clamp(sum[3] / (f32)(over * over), 0.f, 1.f) * 255.f);
                if (i == 0 || j == 0 || i == T - 1 || j == T - 1) q[3] = 0; // nothing from the next square
            }
    }
    out.squares.key = out.key;
    for (u32 n = 0; n < G * G; n++) {
        auto alpha = [&](u32 i, u32 j) { return px[((size_t)((n / G) * T + j) * S + (n % G) * T + i) * 4 + 3]; };
        u32 far = 0; // in half pixels from the middle
        for (u32 j = 0; j < T; j++)
            for (u32 i = 0; i < T; i++)
                if (alpha(i, j) > 6) far = std::max({far, (u32)std::abs((int)(2 * i + 1) - (int)T) + 1, (u32)std::abs((int)(2 * j + 1) - (int)T) + 1});
        far = std::min(far ? far + 2 : 0u, T);
        u64 sum = 0;
        for (u32 j = (T - far) / 2; j < (T + far) / 2; j++)
            for (u32 i = (T - far) / 2; i < (T + far) / 2; i++) sum += alpha(i, j);
        out.squares.half[n] = (u8)((far * 255 + T - 1) / T);
        out.squares.cover[n] = (u8)(far ? sum / ((u64)far * far) : 0);
    }
    u32 mips = 0;
    std::vector<u8> levels;
    for (u32 s = S; s >= G * 4; s /= 2, mips++) {
        for (u32 by = 0; by < s; by += 4)
            for (u32 bx = 0; bx < s; bx += 4) {
                u8 b[16][4], o[16];
                for (u32 k = 0; k < 16; k++) std::memcpy(b[k], &px[((size_t)(by + k / 4) * s + bx + k % 4) * 4], 4);
                bc3_block(b, o);
                levels.insert(levels.end(), o, o + 16);
            }
        std::vector<u8> half((size_t)(s / 2) * (s / 2) * 4);
        for (u32 y = 0; y < s / 2; y++)
            for (u32 x = 0; x < s / 2; x++) {
                u32 a = 0, c[3] = {0, 0, 0};
                for (u32 k = 0; k < 4; k++) {
                    const u8 *q = &px[((size_t)(y * 2 + k / 2) * s + x * 2 + k % 2) * 4];
                    a += q[3];
                    for (int m = 0; m < 3; m++) c[m] += q[m] * q[3];
                }
                u8 *q = &half[((size_t)y * (s / 2) + x) * 4];
                for (int m = 0; m < 3; m++) q[m] = (u8)(a ? c[m] / a : 0);
                q[3] = (u8)(a / 4);
            }
        px.swap(half);
    }
    std::vector<u8> dds;
    put32(dds, 0x20534444u), put32(dds, 124), put32(dds, 0x000A1007u), put32(dds, S), put32(dds, S), put32(dds, S * S), put32(dds, 0), put32(dds, mips);
    for (int k = 0; k < 11; k++) put32(dds, 0);
    put32(dds, 32), put32(dds, 4), put32(dds, 0x35545844u /* DXT5 */);
    for (int k = 0; k < 5; k++) put32(dds, 0);
    put32(dds, 0x00401008u);
    for (int k = 0; k < 4; k++) put32(dds, 0);
    dds.insert(dds.end(), levels.begin(), levels.end());
    char name[64];
    std::snprintf(name, sizeof name, "textures/osk/efsh/%016llx.dds", (unsigned long long)out.key);
    out.name = name;
    TexOptions opt;
    for (u32 &c : opt.cap) c = 0;
    TexResult r;
    if (!convert_dds(dds.data(), dds.size(), out.name, opt, r, err)) return false;
    out.payload = std::move(r.payload);
    return true;
}
}
