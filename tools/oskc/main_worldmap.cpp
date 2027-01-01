// osk-worldmap: what the map screen draws besides the distant land itself -> worldmap.osk (engine/world/world_map.c).
// Skyrim's map; Solstheim's, with Dragonborn, under worldmap/<its form id>/.
//
//   osk-worldmap --data <Skyrim/Data> --paks DIR [--out worldmap.osk]
//
// DIR holds the converted world (world_tamriel.osk, meshes.osk, meshes_lodblk.osk). Opens everything READ-ONLY. Writes
//   worldmap/land.X.Y        the level 32 terrain block at cell X, Y, as converted, drawn with
//   worldmap/land.X.Y.dds    its texture in the colours of the original's map (Lighting technique 0x2480005 of its shaders)
//   worldmap/clouds          the cloud bank: three of the sheets of SkyrimWorldMapCloudBank.nif as one (mapcloud_v.cg),
//                            one's opacity in each colour channel; the fourth is clear above the land
//   worldmap/clouds.dds      their texture
//   worldmap/height.dds      how high the land is: L8, OSK_MAP_HEIGHT_SIZE texels square over OSK_MAP_HEIGHT_SPAN units
//                            around the world's origin, south first
#include "bc_codec.h"
#include "bsa.h"
#include "dds.h"
#include "mesh.h"
#include "pak_read.h"
#include "texture.h"

#include "common/pak_writer.h"

#include <osk/hash.h>
#include <osk/mesh.h>
#include <osk/texture.h>
#include <osk/world.h>
#include <osk/worldmap.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace oska;

namespace {

constexpr int kLandTexels = 512;

struct Image {
    int w = 0, h = 0;
    std::vector<u8> px; // rgba
    // bilinear, wrapping
    void at(f32 u, f32 v, f32 out[3]) const {
        const f32 x = u * (f32)w - 0.5f, y = v * (f32)h - 0.5f;
        const int x0 = (int)std::floor(x), y0 = (int)std::floor(y);
        const f32 fx = x - (f32)x0, fy = y - (f32)y0;
        for (int k = 0; k < 3; k++) out[k] = 0.f;
        for (int j = 0; j < 2; j++)
            for (int i = 0; i < 2; i++) {
                const u8 *p = &px[(size_t)(((y0 + j) % h + h) % h * w + ((x0 + i) % w + w) % w) * 4];
                for (int k = 0; k < 3; k++) out[k] += (f32)p[k] / 255.f * (i ? fx : 1.f - fx) * (j ? fy : 1.f - fy);
            }
    }
};

bool load(const BsaSet &bsa, const std::string &path, Image &im) {
    std::vector<u8> bytes;
    DdsImage dds;
    std::string err;
    if (!bsa.extract(path, bytes) || !dds_parse(bytes.data(), bytes.size(), dds, err)) return false;
    const DdsLevel &l = dds.faces[0][0];
    im.w = (int)l.width, im.h = (int)l.height;
    im.px.assign((size_t)im.w * (size_t)im.h * 4, 0);
    const int bc = dds.format == DdsFormat::BC1 ? 1 : dds.format == DdsFormat::BC2 ? 2 : dds.format == DdsFormat::BC3 ? 3 : 0;
    if (bc) bc_decode_image(bc, l.data.data(), l.width, l.height, im.px.data());
    else im.px = l.data;
    return true;
}

// The land's colour on the original's map, before the light.
void map_colour(f32 c[3], f32 noise) {
    f32 a = std::clamp((0.55f * (c[0] + c[1] + c[2]) - 0.4f) * 1.66667f, 0.f, 1.f); // 1 = snow
    a = a * a * (3.f - 2.f * a);
    noise = 0.8333f * (noise + (0.37f - noise) * a) + 0.37f;
    const f32 at_least[3] = {2.f * (0.27f * a + 0.078f), 2.f * (0.281f * a + 0.098f), 2.f * (0.441f * a - 0.035f)};
    for (int k = 0; k < 3; k++) {
        c[k] *= noise;
        c[k] += (std::max(c[k], at_least[k]) - c[k]) * (0.2f * a + 0.3f);
    }
}

std::vector<u8> texture(u32 format, u32 w, u32 h, const std::vector<std::vector<u8>> &levels, u32 tex_class) {
    OskTextureHeader t{};
    t.magic = OSK_TEXTURE_MAGIC;
    t.version = OSK_TEXTURE_VERSION;
    t.width = t.src_width = (u16)w;
    t.height = t.src_height = (u16)h;
    t.mip_count = (u8)levels.size();
    t.format = (u8)format;
    t.layout = OSK_TEX_LAYOUT_SWIZZLED;
    t.tex_class = (u8)tex_class;
    t.data_offset = sizeof t;
    std::vector<u8> out(sizeof t);
    for (size_t i = 0; i < levels.size(); i++) {
        t.mip_offset[i] = t.data_size;
        t.data_size += (u32)levels[i].size();
        out.insert(out.end(), levels[i].begin(), levels[i].end());
    }
    t.face_size = t.data_size;
    std::memcpy(out.data(), &t, sizeof t);
    return out;
}

std::vector<u8> bc1_texture(std::vector<u8> px, int n) {
    std::vector<std::vector<u8>> levels;
    const u32 size = (u32)n;
    for (;; n /= 2) {
        const int b = std::max(1, n / 4);
        std::vector<u8> blocks((size_t)(b * b) * 8), sw(blocks.size());
        for (int by = 0; by < b; by++)
            for (int bx = 0; bx < b; bx++) {
                u8 t[16][4];
                for (int i = 0; i < 16; i++)
                    std::memcpy(t[i], &px[(size_t)(std::min(by * 4 + i / 4, n - 1) * n + std::min(bx * 4 + i % 4, n - 1)) * 4], 4);
                bc1_encode_block(t, &blocks[(size_t)(by * b + bx) * 8]);
            }
        gxm_swizzle(blocks.data(), sw.data(), 8, (u32)b, (u32)b);
        levels.push_back(sw);
        if (n == 1) break;
        std::vector<u8> half((size_t)(n / 2) * (size_t)(n / 2) * 4);
        for (int y = 0; y < n / 2; y++)
            for (int x = 0; x < n / 2; x++)
                for (int k = 0; k < 4; k++)
                    half[(size_t)(y * (n / 2) + x) * 4 + (size_t)k] =
                        (u8)((px[(size_t)(2 * y * n + 2 * x) * 4 + (size_t)k] + px[(size_t)(2 * y * n + 2 * x + 1) * 4 + (size_t)k] +
                              px[(size_t)((2 * y + 1) * n + 2 * x) * 4 + (size_t)k] + px[(size_t)((2 * y + 1) * n + 2 * x + 1) * 4 + (size_t)k] + 2) / 4);
        px = half;
    }
    return texture(OSK_TEX_UBC1, size, size, levels, OSK_TEXCLASS_LOD);
}

struct Height {
    std::vector<f32> z = std::vector<f32>(OSK_MAP_HEIGHT_SIZE * OSK_MAP_HEIGHT_SIZE, OSK_MAP_HEIGHT_MIN);

    void triangle(const f32 p[3][3]) {
        f32 q[3][2];
        for (int i = 0; i < 3; i++)
            for (int k = 0; k < 2; k++) q[i][k] = (p[i][k] / OSK_MAP_HEIGHT_SPAN + 0.5f) * OSK_MAP_HEIGHT_SIZE - 0.5f;
        const f32 area = (q[1][0] - q[0][0]) * (q[2][1] - q[0][1]) - (q[2][0] - q[0][0]) * (q[1][1] - q[0][1]);
        if (std::fabs(area) < 1e-6f) return;
        const auto range = [&](int k, int &lo, int &hi) {
            lo = std::max(0, (int)std::ceil(std::min({q[0][k], q[1][k], q[2][k]})));
            hi = std::min((int)OSK_MAP_HEIGHT_SIZE - 1, (int)std::floor(std::max({q[0][k], q[1][k], q[2][k]})));
        };
        int x0, x1, y0, y1;
        range(0, x0, x1), range(1, y0, y1);
        for (int y = y0; y <= y1; y++)
            for (int x = x0; x <= x1; x++) {
                f32 w[3];
                for (int i = 0; i < 3; i++) {
                    const f32 *a = q[(i + 1) % 3], *b = q[(i + 2) % 3];
                    w[i] = ((a[0] - (f32)x) * (b[1] - (f32)y) - (b[0] - (f32)x) * (a[1] - (f32)y)) / area;
                }
                if (w[0] < 0.f || w[1] < 0.f || w[2] < 0.f) continue;
                f32 &d = z[(size_t)(y * (int)OSK_MAP_HEIGHT_SIZE + x)];
                d = std::max(d, w[0] * p[0][2] + w[1] * p[1][2] + w[2] * p[2][2]);
            }
    }
    void mesh(const std::vector<u8> &d, f32 ox, f32 oy) {
        const auto *h = (const OskMeshHeader *)(const void *)d.data();
        const auto *subs = (const OskSubmesh *)(const void *)(d.data() + h->submesh_offset);
        const auto *mats = (const OskMaterial *)(const void *)(d.data() + h->material_offset);
        const u16 *idx = (const u16 *)(const void *)(d.data() + h->index_offset);
        for (u32 s = 0; s < h->submesh_count; s++) {
            if (mats[subs[s].material].shader_class == OSK_SHADER_WATER) continue;
            for (u32 i = 0; i + 2 < subs[s].index_count; i += 3) {
                f32 p[3][3];
                for (u32 k = 0; k < 3; k++) {
                    const s16 *v = (const s16 *)(const void *)(d.data() + h->vertex_offset +
                                                               (size_t)(subs[s].vertex_first + idx[subs[s].index_first + i + k]) * h->vertex_stride);
                    for (u32 c = 0; c < 3; c++) p[k][c] = (f32)v[c] * h->pos_scale[c] + h->pos_bias[c];
                    p[k][0] += ox, p[k][1] += oy;
                }
                triangle(p);
            }
        }
    }
    std::vector<u8> payload() const {
        const u32 n = OSK_MAP_HEIGHT_SIZE;
        std::vector<u8> l(n * n), sw(n * n);
        for (u32 i = 0; i < n * n; i++)
            l[i] = (u8)std::lround(std::clamp((z[i] - OSK_MAP_HEIGHT_MIN) / OSK_MAP_HEIGHT_RANGE, 0.f, 1.f) * 255.f);
        gxm_swizzle(l.data(), sw.data(), 1, n, n);
        return texture(OSK_TEX_L8, n, n, {sw}, OSK_TEXCLASS_LOD);
    }
};

const NifGeom *sheet(const NifFile &nif, const char *name) {
    for (const NifGeom &g : nif.geoms)
        if (g.name == name) return &g;
    return nullptr;
}

int fail(const char *what, const std::string &name) {
    std::fprintf(stderr, "osk-worldmap: %s: %s\n", what, name.c_str());
    return 1;
}

// A worldspace with a map of its own.
struct MapOf {
    const char *edid;   // as its terrain's files are named
    const char *pak;    // where its world is
    u32 local;          // its form id without the plugin's byte
    bool dlc;
    const char *bank;   // its clouds (WRLD MODL)
};
const MapOf kMaps[] = {
    {"tamriel", "world_tamriel.osk", 0x3c, false, "meshes/sky/skyrimworldmapcloudbank.nif"},
    {"dlc2solstheimworld", "worlds.osk", 0x800, true, "meshes/dlc02/sky/dlc2worldmapcloudbank_low.nif"},
};
constexpr const char *kCloudTex = "textures/sky/skyrimcloudsmap01.dds";

int one_map(const MapOf &map, const BsaSet &bsa, PakReader &world, PakReader &meshes, PakReader &blocks, const Image &noise, osk::PakWriter &pak) {
    std::vector<u8> w;
    std::string err;
    const auto it = [&](const std::vector<u8> &d) {
        const auto *h = (const OskWorldHeader *)(const void *)d.data();
        return d.size() >= sizeof *h && h->magic == OSK_WORLD_MAGIC && (h->world_form_id & 0xFFFFFFu) == map.local && ((h->world_form_id >> 24) != 0) == map.dlc;
    };
    for (const OskPakEntry &e : world.entries())
        if (e.type == OSK_ASSET_WORLD && world.read(e.key, w) && it(w)) break;
    if (!it(w)) return map.dlc ? 0 : fail("no such world", map.edid);
    const auto *wh = (const OskWorldHeader *)(const void *)w.data();
    char prefix[32] = "worldmap/";
    if (map.dlc) std::snprintf(prefix, sizeof prefix, "worldmap/%08x/", wh->world_form_id);
    const std::string of = prefix;
    Height height;
    u32 land = 0;
    for (u32 i = 0; i < wh->lod_count; i++) {
        const auto &e = ((const OskWorldLodEntry *)(const void *)(w.data() + wh->lod_offset))[i];
        const bool terrain = e.kind == 0 && e.level == OSK_MAP_TERRAIN_LEVEL;
        std::vector<u8> m;
        if (!terrain && !(e.kind == 1 && e.level == OSK_MAP_OBJECT_LEVEL)) continue;
        if (!blocks.read(e.mesh_key, m) && !meshes.read(e.mesh_key, m)) continue;
        height.mesh(m, terrain ? (f32)e.grid_x * 4096.f : 0.f, terrain ? (f32)e.grid_y * 4096.f : 0.f);
        char src[128], name[64];
        std::snprintf(src, sizeof src, "textures/terrain/%s/%s.32.%d.%d.dds", map.edid, map.edid, e.grid_x, e.grid_y);
        Image d;
        if (!terrain || !load(bsa, src, d)) continue;
        std::vector<u8> px((size_t)kLandTexels * kLandTexels * 4, 255);
        for (int y = 0; y < kLandTexels; y++)
            for (int x = 0; x < kLandTexels; x++) {
                const f32 u = ((f32)x + 0.5f) / kLandTexels, v = ((f32)y + 0.5f) / kLandTexels;
                // the block's own edge: no wrapping
                const f32 eu = std::clamp(u, 0.5f / (f32)d.w, 1.f - 0.5f / (f32)d.w), ev = std::clamp(v, 0.5f / (f32)d.h, 1.f - 0.5f / (f32)d.h);
                f32 c[3], n[3];
                d.at(eu, ev, c);
                noise.at(u * 3.f, v * 3.f, n);
                map_colour(c, n[0]);
                for (int k = 0; k < 3; k++) px[(size_t)(y * kLandTexels + x) * 4 + (size_t)k] = (u8)std::lround(std::clamp(c[k], 0.f, 1.f) * 255.f);
            }
        std::snprintf(name, sizeof name, "%sland.%d.%d.dds", prefix, e.grid_x, e.grid_y);
        const std::vector<u8> t = bc1_texture(std::move(px), kLandTexels);
        pak.add(osk_path_key(name), OSK_ASSET_TEXTURE, t.data(), t.size(), name);
        auto *mh = (OskMeshHeader *)(void *)m.data();
        auto *mats = (OskMaterial *)(void *)(m.data() + mh->material_offset);
        for (u32 k = 0; k < mh->material_count; k++)
            if (mats[k].shader_class == OSK_SHADER_LOD) mats[k].diffuse_key = osk_path_key(name);
        name[std::strlen(name) - 4] = 0;
        pak.add(osk_path_key(name), OSK_ASSET_MESH, m.data(), m.size(), name);
        land++;
    }
    const std::vector<u8> ht = height.payload();
    const std::string height_name = of + "height.dds", clouds = of + "clouds";
    pak.add(osk_path_key(height_name.c_str()), OSK_ASSET_TEXTURE, ht.data(), ht.size(), height_name);

    std::vector<u8> bytes;
    NifFile nif;
    const char *const bank = map.bank;
    if (!bsa.extract(bank, bytes, &err) || !nif_parse(bytes.data(), bytes.size(), nif, err)) return fail(bank, err);
    const NifGeom *const low = sheet(nif, "WorldMapCloudBank_Low:0");
    const NifGeom *const s[3] = {low ? low : sheet(nif, "DLC2WorldMapCloudBank_Low:0"), sheet(nif, "WorldMapCloudBank_Mid"), sheet(nif, "WorldMapCloudBank_Top")};
    if (!s[0] || !s[1] || !s[2]) return fail("not the cloud sheets", bank);
    const auto over = [&](size_t k, const f32 *at) { // the sheet's point there, or its count
        const size_t n = s[k]->pos.size() / 3;
        size_t o = 0;
        while (o < n && (std::fabs(s[k]->pos[o * 3] - at[0]) > 1.f || std::fabs(s[k]->pos[o * 3 + 1] - at[1]) > 1.f)) o++;
        return o;
    };
    if (std::getenv("OSK_WORLDMAP_FIT")) // how each sheet's texture lies: least squares of u, v over x, y (mapcloud_v.cg)
        for (const NifGeom *x : s) {
            double A[3][3] = {}, B[3][2] = {};
            for (size_t v = 0; v < x->pos.size() / 3; v++) {
                const double q[3] = {x->pos[v * 3] * 1e-5, x->pos[v * 3 + 1] * 1e-5, 1.0};
                for (int i = 0; i < 3; i++) {
                    for (int j = 0; j < 3; j++) A[i][j] += q[i] * q[j];
                    for (int j = 0; j < 2; j++) B[i][j] += q[i] * x->uv[v * 2 + (size_t)j];
                }
            }
            for (int i = 0; i < 3; i++)
                for (int r = 0; r < 3; r++) {
                    if (r == i) continue;
                    const double f = A[r][i] / A[i][i];
                    for (int j = 0; j < 3; j++) A[r][j] -= f * A[i][j];
                    for (int j = 0; j < 2; j++) B[r][j] -= f * B[i][j];
                }
            std::fprintf(stderr, "  %s:", x->name.c_str());
            for (int j = 0; j < 2; j++) std::fprintf(stderr, " (%f %f %f)", B[0][j] / A[0][0], B[1][j] / A[1][1], B[2][j] / A[2][2]);
            std::fprintf(stderr, " z %.0f\n", (double)x->pos[2]);
        }
    NifGeom g = *s[1];
    const size_t nv = g.pos.size() / 3;
    bool one = s[0]->pos.size() == s[1]->pos.size() && s[1]->pos.size() == s[2]->pos.size();
    for (size_t v = 0; one && v < nv; v++) { // the same points in another order: drawn as one sheet
        for (size_t k = 0; one && k < 3; k++) {
            const size_t o = over(k, &g.pos[v * 3]);
            if (o == nv) one = false;
            else g.col[v * 4 + k] = s[k]->col[o * 4 + 3];
        }
        g.col[v * 4 + 3] = 1.f;
    }
    if (!one && !map.dlc) return fail("the sheets do not lie over each other", bank);
    std::vector<NifGeom> sheets(1, g);
    if (!one) { // each for itself, its opacity in its own channel
        sheets.clear();
        for (size_t k = 0; k < 3; k++) {
            NifGeom x = *s[k];
            for (size_t v = 0; v < x.pos.size() / 3; v++) {
                const f32 a = x.col[v * 4 + 3];
                for (size_t c = 0; c < 4; c++) x.col[v * 4 + c] = c == k ? a : c == 3 ? 1.f : 0.f;
            }
            sheets.push_back(std::move(x));
        }
    }
    nif.geoms = std::move(sheets);
    MeshOptions mo;
    mo.lod_levels = 0;
    mo.matanim = false;
    MeshResult mr;
    if (!build_mesh(nif, bank, mo, mr, err)) return fail(bank, err);
    auto *mh = (OskMeshHeader *)(void *)mr.payload.data();
    auto *cm = (OskMaterial *)(void *)(mr.payload.data() + mh->material_offset);
    for (u32 k = 0; k < mh->material_count; k++) {
        cm[k].shader_class = OSK_SHADER_MAP_CLOUD;
        cm[k].diffuse_key = osk_path_key(OSK_MAP_CLOUDS ".dds");
        cm[k].normal_key = osk_path_key(height_name.c_str());
        cm[k].env_mask_key = 0;
        cm[k].flags = OSK_MAT_EFFECT | OSK_MAT_ALPHA_BLEND | OSK_MAT_NO_ZWRITE | OSK_MAT_EFFECT_LIT | OSK_MAT_VERTEX_COLOR;
    }
    pak.add(osk_path_key(clouds.c_str()), OSK_ASSET_MESH, mr.payload.data(), mr.payload.size(), clouds);
    std::printf("%s: %u land blocks, clouds %u triangles\n", map.edid, land, mh->index_count / 3);
    return 0;
}

} // namespace

int main(int argc, char **argv) {
    std::string data, paks, out = "worldmap.osk", err;
    for (int i = 1; i + 1 < argc; i += 2) {
        const std::string a = argv[i];
        if (a == "--data") data = argv[i + 1];
        else if (a == "--paks") paks = argv[i + 1];
        else if (a == "--out") out = argv[i + 1];
    }
    if (data.empty() || paks.empty()) {
        std::fprintf(stderr, "usage: osk-worldmap --data <Skyrim/Data> --paks DIR [--out worldmap.osk]\n");
        return 2;
    }
    BsaSet bsa;
    if (!bsa.open_data_dir(data, {"Meshes", "Textures"}, &err)) return fail("archives", err);
    PakReader meshes, blocks;
    if (!meshes.open(paks + "/meshes.osk", &err) || !blocks.open(paks + "/meshes_lodblk.osk", &err)) return fail("paks", err);
    osk::PakWriter pak;
    if (!pak.open(out)) return fail("cannot write", out);
    Image noise;
    if (!load(bsa, "textures/terrain/noise.dds", noise)) return fail("missing", "textures/terrain/noise.dds");
    for (const MapOf &m : kMaps) {
        PakReader world;
        if (!world.open(paks + "/" + m.pak, &err)) {
            if (m.dlc) continue;
            return fail("paks", err);
        }
        if (one_map(m, bsa, world, meshes, blocks, noise, pak)) return 1;
    }
    std::vector<u8> bytes;
    TexResult tr;
    if (!bsa.extract(kCloudTex, bytes, &err) || !convert_dds(bytes.data(), bytes.size(), kCloudTex, TexOptions(), tr, err)) return fail(kCloudTex, err);
    pak.add(osk_path_key(OSK_MAP_CLOUDS ".dds"), OSK_ASSET_TEXTURE, tr.payload.data(), tr.payload.size(), OSK_MAP_CLOUDS ".dds");
    if (!pak.finish()) return fail("cannot write", out);
    return 0;
}
