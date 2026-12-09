// osk-map (T-GLITCH3): bakes the world map map.osk (shared/include/osk/map.h) from the world's LOD16 terrain textures
// (textures/terrain/<world>/<world>.16.X.Y.dds + _n) and its map marker references (REFR XMRK / TNAM / FNAM).
//
//   osk-map --data <Skyrim/Data> --out DIR/map.osk [--world Tamriel] [--size 2048] [--preview FILE.ppm]
//           [--plugins Skyrim.esm,Update.esm]
//
// Opens the install READ-ONLY. --size 1024/2048/4096 = 8/16/32 texels per cell (LOD16 art is 16 per cell); the image
// always spans 128 cells, centred on the world's cell grid. 2048 = 2 MB of BC1 (UBC1, GXM swizzled).
#include "bc_codec.h"
#include "bsa.h"
#include "dds.h"
#include "esm_reader.h"
#include "texture.h"
#include "world_convert.h"

#include <osk/map.h>
#include <osk/texture.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

using namespace osk::esm;

namespace {

constexpr int kCells = 128;          // the image spans 128 x 128 cells
constexpr f32 kCell = 4096.f;

struct Img {
    int w = 0, h = 0;
    std::vector<f32> px;  // rgb, 0..1
    f32 *at(int x, int y) { return &px[((size_t)y * w + x) * 3]; }
};

bool load_dds_rgba(const oska::BsaSet &bsas, const std::string &path, std::vector<u8> &rgba, int &w, int &h) {
    std::vector<u8> bytes;
    if (!bsas.extract(path, bytes)) return false;
    oska::DdsImage dds;
    std::string err;
    if (!oska::dds_parse(bytes.data(), bytes.size(), dds, err) || dds.faces.empty() || dds.faces[0].empty()) return false;
    const auto &l0 = dds.faces[0][0];
    w = (int)l0.width;
    h = (int)l0.height;
    rgba.assign((size_t)w * h * 4, 0);
    switch (dds.format) {
    case oska::DdsFormat::BC1: oska::bc_decode_image(1, l0.data.data(), l0.width, l0.height, rgba.data()); break;
    case oska::DdsFormat::BC2: oska::bc_decode_image(2, l0.data.data(), l0.width, l0.height, rgba.data()); break;
    case oska::DdsFormat::BC3: oska::bc_decode_image(3, l0.data.data(), l0.width, l0.height, rgba.data()); break;
    case oska::DdsFormat::RGBA8: std::memcpy(rgba.data(), l0.data.data(), std::min(rgba.size(), l0.data.size())); break;
    default: return false;
    }
    return true;
}

// Box/bilinear sample of an RGBA8 image at texel-centre coordinates (x, y) in 0..w, 0..h.
void sample(const std::vector<u8> &im, int w, int h, f32 x, f32 y, f32 out[4]) {
    x -= 0.5f;
    y -= 0.5f;
    int x0 = (int)std::floor(x), y0 = (int)std::floor(y);
    f32 fx = x - x0, fy = y - y0;
    for (int k = 0; k < 4; k++) out[k] = 0.f;
    for (int j = 0; j < 2; j++)
        for (int i = 0; i < 2; i++) {
            int xi = std::clamp(x0 + i, 0, w - 1), yi = std::clamp(y0 + j, 0, h - 1);
            f32 wgt = (i ? fx : 1.f - fx) * (j ? fy : 1.f - fy);
            const u8 *p = &im[((size_t)yi * w + xi) * 4];
            for (int k = 0; k < 4; k++) out[k] += wgt * p[k] / 255.f;
        }
}

// BC1 block with punch-through alpha (3-colour mode, index 3 = transparent) for the arrow strip.
void bc1_encode_alpha(const u8 px[16][4], u8 out[8]) {
    int lo = -1, hi = -1;
    f32 llo = 1e9f, lhi = -1.f;
    for (int i = 0; i < 16; i++) {
        if (px[i][3] < 128) continue;
        f32 l = 0.3f * px[i][0] + 0.59f * px[i][1] + 0.11f * px[i][2];
        if (l < llo) llo = l, lo = i;
        if (l > lhi) lhi = l, hi = i;
    }
    u16 c0 = 0, c1 = 0;
    if (lo >= 0) {
        f32 a[3] = {(f32)px[lo][0], (f32)px[lo][1], (f32)px[lo][2]}, b[3] = {(f32)px[hi][0], (f32)px[hi][1], (f32)px[hi][2]};
        c0 = oska::bc_to565(a);
        c1 = oska::bc_to565(b);
        if (c0 > c1) std::swap(c0, c1);  // c0 <= c1 selects the 3-colour + transparent mode
    }
    u8 pal[3][3];
    oska::bc_565(c0, pal[0]);
    oska::bc_565(c1, pal[1]);
    for (int k = 0; k < 3; k++) pal[2][k] = (u8)((pal[0][k] + pal[1][k]) / 2);
    u32 idx = 0;
    for (int i = 0; i < 16; i++) {
        int best = 3;
        if (px[i][3] >= 128) {
            f32 bd = 1e30f;
            for (int p = 0; p < 3; p++) {
                f32 d = 0;
                for (int k = 0; k < 3; k++) { f32 x = (f32)px[i][k] - pal[p][k]; d += x * x; }
                if (d < bd) bd = d, best = p;
            }
        }
        idx |= (u32)best << (2 * i);
    }
    out[0] = (u8)c0; out[1] = (u8)(c0 >> 8); out[2] = (u8)c1; out[3] = (u8)(c1 >> 8);
    out[4] = (u8)idx; out[5] = (u8)(idx >> 8); out[6] = (u8)(idx >> 16); out[7] = (u8)(idx >> 24);
}

// Player arrow, pointing north (-y in image space) at heading 0; own simple shape: an arrowhead with a notch.
bool in_arrow(f32 x, f32 y, f32 r) {
    const f32 P[4][2] = {{0.f, -0.95f}, {0.72f, 0.80f}, {0.f, 0.38f}, {-0.72f, 0.80f}};
    // point in the concave quad = in triangle (0,1,2) or (0,2,3)
    auto tri = [&](int a, int b, int c) {
        auto s = [&](int i, int j) {
            return (P[j][0] * r - P[i][0] * r) * (y - P[i][1] * r) - (P[j][1] * r - P[i][1] * r) * (x - P[i][0] * r);
        };
        f32 d1 = s(a, b), d2 = s(b, c), d3 = s(c, a);
        return (d1 >= 0 && d2 >= 0 && d3 >= 0) || (d1 <= 0 && d2 <= 0 && d3 <= 0);
    };
    return tri(0, 1, 2) || tri(0, 2, 3);
}

}  // namespace

int main(int argc, char **argv) {
    std::string data_dir, out, world_name = "Tamriel", plugins = "Skyrim.esm,Update.esm", preview;
    int size = 2048;
    for (int i = 1; i < argc; i++) {
        const std::string a = argv[i];
        if (a == "--data" && i + 1 < argc) data_dir = argv[++i];
        else if (a == "--out" && i + 1 < argc) out = argv[++i];
        else if (a == "--world" && i + 1 < argc) world_name = argv[++i];
        else if (a == "--size" && i + 1 < argc) size = std::atoi(argv[++i]);
        else if (a == "--preview" && i + 1 < argc) preview = argv[++i];
        else if (a == "--plugins" && i + 1 < argc) plugins = argv[++i];
        else {
            std::fprintf(stderr, "usage: osk-map --data <Skyrim Data dir> --out map.osk [--world Tamriel] [--size 2048] "
                                 "[--preview file.ppm] [--plugins a.esm,b.esm]\n");
            return a == "-h" || a == "--help" ? 0 : 2;
        }
    }
    if (data_dir.empty() || out.empty() || (size != 1024 && size != 2048 && size != 4096)) {
        std::fprintf(stderr, "osk-map: --data and --out are required; --size is 1024, 2048 or 4096\n");
        return 2;
    }
    LoadOrder lo;
    std::string err;
    for (size_t p = 0; p <= plugins.size();) {
        size_t c = plugins.find(',', p);
        if (c == std::string::npos) c = plugins.size();
        const std::string name = plugins.substr(p, c - p);
        p = c + 1;
        if (!name.empty() && !lo.add_file(data_dir + "/" + name, &err)) {
            std::fprintf(stderr, "osk-map: %s\n", err.c_str());
            return 1;
        }
    }
    if (!lo.build(&err)) {
        std::fprintf(stderr, "osk-map: %s\n", err.c_str());
        return 1;
    }
    const auto infos = osk::world::list_worlds(lo);
    const osk::world::WorldInfo *wi = nullptr;
    for (const auto &w : infos)
        if (strcasecmp(w.edid.c_str(), world_name.c_str()) == 0) wi = &w;
    if (!wi || wi->max_x < wi->min_x) {
        std::fprintf(stderr, "osk-map: no world '%s' with cells\n", world_name.c_str());
        return 1;
    }
    std::vector<u32> children;
    for (const auto &w : infos)
        if (w.parent == wi->form_id) children.push_back(w.form_id);

    // ---- image: 128 x 128 cells, origin aligned to the LOD16 blocks
    const int ppc = size / kCells;  // texels per cell
    auto align16 = [](int c) { return (int)std::floor(c / 16.0) * 16; };
    const int ox = align16((wi->min_x + wi->max_x + 1) / 2 - kCells / 2), oy = align16((wi->min_y + wi->max_y + 1) / 2 - kCells / 2);
    if (wi->min_x < ox || wi->max_x >= ox + kCells || wi->min_y < oy || wi->max_y >= oy + kCells)
        std::fprintf(stderr, "osk-map: warning: cells x %d..%d y %d..%d exceed the %d-cell image at %d %d\n", wi->min_x,
                     wi->max_x, wi->min_y, wi->max_y, kCells, ox, oy);
    oska::BsaSet bsas;
    if (!bsas.open_data_dir(data_dir, {"Textures"}, &err)) {
        std::fprintf(stderr, "osk-map: %s\n", err.c_str());
        return 1;
    }
    Img img;
    img.w = img.h = size;
    img.px.assign((size_t)size * size * 3, 0.f);
    std::vector<u8> mask((size_t)size * size, 0);  // 1 = terrain art present
    std::string lw = wi->edid;
    for (auto &ch : lw) ch = (char)std::tolower((unsigned char)ch);
    int blocks = 0, missing = 0;
    const f32 L[3] = {-0.48f, 0.56f, 0.67f};  // light from the north-west, above
    for (int by = oy; by < oy + kCells; by += 16)
        for (int bx = ox; bx < ox + kCells; bx += 16) {
            char base[160];
            std::snprintf(base, sizeof base, "textures/terrain/%s/%s.16.%d.%d", lw.c_str(), lw.c_str(), bx, by);
            std::vector<u8> d, n;
            int dw, dh, nw = 0, nh = 0;
            if (!load_dds_rgba(bsas, std::string(base) + ".dds", d, dw, dh)) { missing++; continue; }
            const bool have_n = load_dds_rgba(bsas, std::string(base) + "_n.dds", n, nw, nh);
            blocks++;
            const int bpx = 16 * ppc, x0 = (bx - ox) * ppc, y0 = (oy + kCells - (by + 16)) * ppc;
            for (int y = 0; y < bpx; y++)
                for (int x = 0; x < bpx; x++) {
                    f32 c[4], nn[4] = {0.5f, 0.5f, 1.f, 1.f};
                    const f32 u = (x + 0.5f) / bpx, v = (y + 0.5f) / bpx;
                    sample(d, dw, dh, u * dw, v * dh, c);
                    if (have_n) sample(n, nw, nh, u * nw, v * nh, nn);
                    f32 N[3] = {nn[0] * 2.f - 1.f, nn[1] * 2.f - 1.f, nn[2] * 2.f - 1.f};
                    f32 l = std::sqrt(N[0] * N[0] + N[1] * N[1] + N[2] * N[2]);
                    if (l < 1e-3f) N[0] = N[1] = 0.f, N[2] = l = 1.f;
                    f32 ndl = std::max(0.f, (N[0] * L[0] + N[1] * L[1] + N[2] * L[2]) / l);
                    f32 lum = 0.30f * c[0] + 0.59f * c[1] + 0.11f * c[2];
                    f32 shade = 0.30f + 1.05f * ndl;
                    f32 *o = img.at(x0 + x, y0 + y);
                    static const f32 tint[3] = {0.96f, 0.99f, 1.06f};
                    for (int k = 0; k < 3; k++) {
                        f32 g = lum + (c[k] - lum) * 0.55f;   // the game's map is a desaturated, cool rendering
                        o[k] = std::pow(std::clamp(g * shade * tint[k] * 1.10f, 0.f, 1.f), 0.82f);
                    }
                    mask[(size_t)(y0 + y) * size + x0 + x] = 1;
                }
        }
    // usable rect (world units) and the dim surround: outside the world's cells, or no art
    const f32 org[2] = {ox * kCell, (oy + kCells) * kCell}, upt = kCell / ppc;
    const f32 usable[4] = {(wi->min_x - 1) * kCell, (wi->min_y - 1) * kCell, (wi->max_x + 2) * kCell, (wi->max_y + 2) * kCell};
    for (int y = 0; y < size; y++)
        for (int x = 0; x < size; x++) {
            const f32 wx = org[0] + (x + 0.5f) * upt, wy = org[1] - (y + 0.5f) * upt;
            f32 *o = img.at(x, y);
            if (!mask[(size_t)y * size + x]) { o[0] = 0.11f; o[1] = 0.12f; o[2] = 0.14f; continue; }
            f32 ex = std::max({usable[0] - wx, wx - usable[2], 0.f}), ey = std::max({usable[1] - wy, wy - usable[3], 0.f});
            f32 f = std::clamp(1.f - std::sqrt(ex * ex + ey * ey) / (4.f * kCell), 0.25f, 1.f);
            for (int k = 0; k < 3; k++) o[k] *= f;
        }
    // ---- player arrow frames (bottom-left corner: south of every usable cell)
    const int asz = 32, afr = 16, ax = 0, ay = size - asz;
    if (ay < (int)((org[1] - usable[1]) / upt))
        std::fprintf(stderr, "osk-map: warning: arrow strip overlaps the usable rect\n");
    std::vector<u8> amask((size_t)size * asz, 0);  // alpha of the strip rows (1 = opaque)
    for (int f = 0; f < afr; f++) {
        const f32 a = (f32)f * 6.2831853f / afr, ca = std::cos(a), sa = std::sin(a);
        for (int y = 0; y < asz; y++)
            for (int x = 0; x < asz; x++) {
                const f32 px = x + 0.5f - asz * 0.5f, py = y + 0.5f - asz * 0.5f;
                // rotate the sample back to heading 0 (image y points south; clockwise heading)
                auto inside = [&](f32 qx, f32 qy, f32 r) { return in_arrow(qx * ca + qy * sa, -qx * sa + qy * ca, r); };
                const bool fill = inside(px, py, 12.f), edge = inside(px, py, 14.5f);
                f32 *o = img.at(ax + f * asz + x, ay + y);
                if (fill) { o[0] = 0.98f; o[1] = 0.92f; o[2] = 0.74f; }
                else if (edge) { o[0] = 0.10f; o[1] = 0.08f; o[2] = 0.06f; }
                amask[(size_t)y * size + ax + f * asz + x] = fill || edge;
            }
    }
    for (int y = 0; y < 8; y++)  // solid white square (map.h): the screen's tinted panels
        for (int x = 0; x < 8; x++) {
            f32 *o = img.at(ax + afr * asz + x, ay + y);
            o[0] = o[1] = o[2] = 1.f;
            amask[(size_t)y * size + ax + afr * asz + x] = 1;
        }
    // ---- BC1 encode (row-major blocks) + GXM swizzle
    const u32 bw = (u32)size / 4, bh = (u32)size / 4;
    std::vector<u8> blocks_lin((size_t)bw * bh * 8), blocks_sw(blocks_lin.size());
    for (u32 by = 0; by < bh; by++)
        for (u32 bx = 0; bx < bw; bx++) {
            u8 px[16][4];
            bool alpha = false;
            for (int i = 0; i < 16; i++) {
                const int x = (int)bx * 4 + (i & 3), y = (int)by * 4 + (i >> 2);
                const f32 *o = img.at(x, y);
                for (int k = 0; k < 3; k++) px[i][k] = (u8)std::lround(std::clamp(o[k], 0.f, 1.f) * 255.f);
                px[i][3] = 255;
                if (y >= ay && x >= ax && x < ax + afr * asz + 8) {
                    px[i][3] = amask[(size_t)(y - ay) * size + x] ? 255 : 0;
                    alpha = true;
                }
            }
            u8 *dst = &blocks_lin[((size_t)by * bw + bx) * 8];
            if (alpha) bc1_encode_alpha(px, dst);
            else oska::bc1_encode_block(px, dst);
        }
    oska::gxm_swizzle(blocks_lin.data(), blocks_sw.data(), 8, bw, bh);

    // ---- markers
    std::vector<OskMapMarker> markers;
    int marker_children = 0;
    for (const auto &r : lo.records()) {
        if (r.type != tag("REFR") || r.deleted()) continue;
        bool child = std::find(children.begin(), children.end(), r.parent_world) != children.end();
        if (r.parent_world != wi->form_id && !child) continue;
        if (lo.winner(r.form_id) != &r) continue;
        RecordData d;
        if (!lo.read(r, d) || !d.find(tag("XMRK"))) continue;
        OskMapMarker m{};
        m.ref = r.form_id;
        if (const Subrecord *s = d.find(tag("TNAM")); s && s->size >= 1) m.type = s->data[0];
        if (const Subrecord *s = d.find(tag("FNAM")); s && s->size >= 1) m.flags = s->data[0];
        markers.push_back(m);
        marker_children += child;
    }
    std::sort(markers.begin(), markers.end(), [](const OskMapMarker &a, const OskMapMarker &b) { return a.ref < b.ref; });

    // ---- file
    OskMapHeader h{};
    h.magic = OSK_MAP_MAGIC;
    h.version = OSK_MAP_VERSION;
    h.header_size = sizeof h;
    h.world = wi->form_id;
    h.width = h.height = (u16)size;
    h.format = OSK_TEX_UBC1;
    h.layout = OSK_TEX_LAYOUT_SWIZZLED;
    h.marker_count = (u16)markers.size();
    h.origin[0] = org[0];
    h.origin[1] = org[1];
    h.units_per_texel = upt;
    std::memcpy(h.usable, usable, sizeof usable);
    h.arrow_x = (u16)ax;
    h.arrow_y = (u16)ay;
    h.arrow_size = (u8)asz;
    h.arrow_frames = (u8)afr;
    h.marker_off = sizeof h;
    h.child_count = (u16)children.size();
    h.child_off = h.marker_off + (u32)(markers.size() * sizeof(OskMapMarker));
    h.image_off = (h.child_off + (u32)(children.size() * 4) + 127u) & ~127u;
    h.image_size = (u32)blocks_sw.size();
    std::vector<u8> file(h.image_off + h.image_size, 0);
    std::memcpy(file.data(), &h, sizeof h);
    if (!markers.empty()) std::memcpy(file.data() + h.marker_off, markers.data(), markers.size() * sizeof(OskMapMarker));
    if (!children.empty()) std::memcpy(file.data() + h.child_off, children.data(), children.size() * 4);
    std::memcpy(file.data() + h.image_off, blocks_sw.data(), blocks_sw.size());
    const std::string tmp = out + ".tmp";
    FILE *f = std::fopen(tmp.c_str(), "wb");
    if (!f || std::fwrite(file.data(), 1, file.size(), f) != file.size() || std::fclose(f) != 0 ||
        std::rename(tmp.c_str(), out.c_str()) != 0) {
        std::fprintf(stderr, "osk-map: cannot write %s\n", out.c_str());
        return 1;
    }
    if (!preview.empty()) {  // decoded BC1 (what the Vita samples), as PPM
        FILE *p = std::fopen(preview.c_str(), "wb");
        if (p) {
            std::fprintf(p, "P6\n%d %d\n255\n", size, size);
            std::vector<u8> row((size_t)size * 3);
            std::vector<u8> rgba((size_t)size * 4 * 4);
            for (u32 by = 0; by < bh; by++) {
                oska::bc_decode_image(1, &blocks_lin[(size_t)by * bw * 8], (u32)size, 4, rgba.data());
                for (int yy = 0; yy < 4; yy++) {
                    for (int x = 0; x < size; x++)
                        for (int k = 0; k < 3; k++) {
                            const u8 *q = &rgba[((size_t)yy * size + x) * 4];
                            row[(size_t)x * 3 + k] = q[3] ? q[k] : (u8)((x / 4 + yy) & 1 ? 255 : 0);
                        }
                    std::fwrite(row.data(), 1, row.size(), p);
                }
            }
            std::fclose(p);
        }
    }
    std::printf("osk-map: %s: world %s %08X, %dx%d BC1 (%.0f units/texel), cells x %d..%d y %d..%d, %d LOD16 blocks "
                "(%d absent), %zu markers (%d in %zu child worlds), %zu bytes\n",
                out.c_str(), wi->edid.c_str(), wi->form_id, size, size, (double)upt, ox, ox + kCells - 1, oy,
                oy + kCells - 1, blocks, missing, markers.size(), marker_children, children.size(), file.size());
    return 0;
}
