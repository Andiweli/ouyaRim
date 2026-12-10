// T-SKY: osk-sky converter (tools/oskc/sky_convert.cpp) and the OSKY contract (shared/include/osk/sky.h).
// Synthetic NifFile geometry only.
#include "sky_convert.h"
#include "util.h"

#include <osk/hash.h>
#include <osk/sky.h>

#include <cmath>
#include <cstdio>
#include <cstring>

using namespace oska;

static int g_checks = 0, g_fail = 0;
#define CHECK(c)                                                                         \
    do {                                                                                 \
        g_checks++;                                                                      \
        if (!(c)) { g_fail++; std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } \
    } while (0)
#define CHECK_NEAR(a, b, eps) CHECK(std::fabs((double)(a) - (double)(b)) <= (eps))

static NifGeom cloud_shape(const char *name, int type = 3) {
    NifGeom g;
    g.name = name;
    g.mat.kind = NifMaterial::OTHER;
    g.mat.shader_block = "BSSkyShaderProperty";
    g.mat.sky_object_type = (u32)type;
    return g;
}

static void vert(NifGeom &g, f32 x, f32 y, f32 z, f32 u, f32 v, f32 a) {
    g.pos.insert(g.pos.end(), {x, y, z});
    g.uv.insert(g.uv.end(), {u, v});
    g.col.insert(g.col.end(), {1.0f, 0.0f, 0.0f, a});
}

// Upper hemisphere as an octahedron cap (4 triangles, apex at the zenith), radius r.
static NifGeom cap(const char *name, f32 r) {
    NifGeom g = cloud_shape(name);
    vert(g, 0, 0, r, 0.5f, 1.0f, 1.0f);
    vert(g, r, 0, 0, 0.0f, 0.0f, 1.0f);
    vert(g, 0, r, 0, 0.25f, 0.0f, 1.0f);
    vert(g, -r, 0, 0, 0.5f, 0.0f, 1.0f);
    vert(g, 0, -r, 0, 0.75f, 0.0f, 1.0f);
    g.tris = {0, 1, 2, 0, 2, 3, 0, 3, 4, 0, 4, 1};
    return g;
}

int main() {
    NifFile nif;
    nif.geoms.push_back(cap("01_Cap", 500.0f));
    nif.geoms.push_back(cloud_shape("Moon", 7)); // not a cloud shape: skipped, no layer
    {
        NifGeom g = cloud_shape("02_Band");
        vert(g, 400, 0, 0, 0, 0, 0.0f);
        vert(g, 0, 400, 0, 1, 0, 0.0f);
        vert(g, 0, 0, 400, 0, 1, 0.0f);   // all-zero-alpha triangle: dropped
        vert(g, -400, 0, 50, 2, 1, 0.5f);
        g.tris = {0, 1, 2, 1, 2, 3};
        g.mat.uv_scale[0] = 2.0f;
        g.mat.uv_offset[1] = 0.25f;
        nif.geoms.push_back(g);
    }
    SkyBuildResult r;
    std::string err;
    CHECK(sky_build(nif, osk_path_key("meshes/sky/clouds.nif"), r, err));
    CHECK(r.layers.size() == 2 && r.skipped_non_cloud == 1);
    CHECK(osk_sky_validate(r.payload.data(), (u32)r.payload.size()) == 0);
    OskSkyHeader h;
    std::memcpy(&h, r.payload.data(), sizeof h);
    CHECK(h.magic == OSK_SKY_MAGIC && h.version == OSK_SKY_VERSION && h.layer_count == 2 && h.vertex_count == 9);
    CHECK(h.index_count == 12 + 3 && h.source_key == osk_path_key("meshes/sky/clouds.nif"));
    CHECK((h.layer_offset % 16) == 0 && (h.vertex_offset % 16) == 0 && (h.index_offset % 16) == 0);
    OskSkyLayer l[2];
    std::memcpy(l, r.payload.data() + h.layer_offset, sizeof l);
    CHECK(std::strcmp(l[0].name, "01_Cap") == 0 && std::strcmp(l[1].name, "02_Band") == 0);
    CHECK(l[0].vertex_first == 0 && l[0].vertex_count == 5 && l[0].index_count == 12 && !(l[0].flags & OSK_SKY_LAYER_VERTEX_ALPHA));
    CHECK(l[1].vertex_first == 5 && l[1].vertex_count == 4 && l[1].index_count == 3 && (l[1].flags & OSK_SKY_LAYER_VERTEX_ALPHA));
    CHECK(r.layers[1].dropped_zero_alpha == 1);
    CHECK(l[1].uv_scale[0] == 2.0f && l[1].uv_scale[1] == 1.0f && l[1].uv_offset[1] == 0.25f);
    CHECK_NEAR(l[0].solid_angle, 2.0 * M_PI, 1e-3);       // the cap covers the whole upper hemisphere
    CHECK_NEAR(l[0].alpha_solid_angle, 2.0 * M_PI, 1e-3);
    CHECK(l[1].alpha_solid_angle < l[1].solid_angle);
    // vertex encoding: zenith vertex of layer 0, last vertex of layer 1
    const u8 *v0 = r.payload.data() + h.vertex_offset;
    s16 p[4];
    u16 uv[2];
    std::memcpy(p, v0, 8);
    std::memcpy(uv, v0 + 12, 4);
    CHECK(p[0] == 0 && p[1] == 0 && p[2] == 32767 && p[3] == 0);
    CHECK_NEAR(p[2] * h.pos_scale, 500.0, 0.05);
    CHECK(f16_to_f32(uv[0]) == 0.5f && f16_to_f32(uv[1]) == 1.0f && v0[16] == 255 && v0[19] == 255);
    const u8 *v8 = v0 + 8 * OSK_SKY_VERTEX_STRIDE;
    std::memcpy(p, v8, 8);
    std::memcpy(uv, v8 + 12, 4);
    CHECK(p[0] < 0 && p[2] > 0 && f16_to_f32(uv[0]) == 2.0f && v8[19] == 128);
    // indices are relative to the layer's first vertex
    u16 ix[3];
    std::memcpy(ix, r.payload.data() + h.index_offset + l[1].index_first * 2, 6);
    CHECK(ix[0] == 1 && ix[1] == 2 && ix[2] == 3);

    // coverage: the full cap covers every sky pixel exactly once (both faces count, it is not double-sided here)
    SkyCoverage c = sky_coverage(r.payload, 0.3f, 0.0f, 65.0f * (f32)M_PI / 180.0f, 96, 54);
    CHECK(c.sky_pixels > 96 * 54 * 4 / 10 && c.sky_pixels <= 96 * 54 / 2 + 96);
    CHECK(c.covered.size() == 2 && c.covered[0] == c.sky_pixels);
    CHECK_NEAR(c.alpha_sum[0], c.sky_pixels, 1e-3 * c.sky_pixels);
    SkyCoverage up = sky_coverage(r.payload, 0.0f, (f32)M_PI / 2 - 0.01f, 65.0f * (f32)M_PI / 180.0f, 96, 54);
    CHECK(up.sky_pixels == 96 * 54 && up.covered[0] == up.sky_pixels);

    // contract checks
    std::vector<u8> bad = r.payload;
    bad[0] ^= 1;
    CHECK(osk_sky_validate(bad.data(), (u32)bad.size()) == -1);
    bad = r.payload;
    u16 big = 9;
    std::memcpy(bad.data() + h.index_offset, &big, 2);
    CHECK(osk_sky_validate(bad.data(), (u32)bad.size()) == -9);
    CHECK(osk_sky_validate(r.payload.data(), (u32)r.payload.size() - 1) == -2); // shorter than total_size
    NifFile none;
    none.geoms.push_back(cloud_shape("Moon", 7));
    SkyBuildResult r2;
    CHECK(!sky_build(none, 0, r2, err) && !err.empty());

    // star dome: object type 5 only, texture keys per layer, same layout and validator
    NifFile sky;
    sky.geoms.push_back(cap("01_Cap", 500.0f));
    for (int k = 0; k < 2; k++) {
        NifGeom g = cap(k ? "Galaxy" : "Stars", 300.0f);
        g.mat.sky_object_type = 5;
        g.mat.sky_source = k ? "Sky\\B.dds" : "textures\\Sky\\A.dds";
        sky.geoms.push_back(g);
    }
    SkyBuildResult st;
    CHECK(sky_build_stars(sky, osk_path_key("meshes/sky/stars.nif"), st, err));
    CHECK(st.layers.size() == 2 && st.skipped_non_cloud == 1 && st.layers[0].name == "Stars");
    CHECK(st.textures.size() == 2 && st.textures[0] == "textures/sky/a.dds" && st.textures[1] == "textures/sky/b.dds");
    CHECK(osk_sky_validate(st.payload.data(), (u32)st.payload.size()) == 0);
    std::memcpy(&h, st.payload.data(), sizeof h);
    CHECK(h.texture_offset && h.texture_offset % 16 == 0 && h.layer_count == 2 && h.index_count == 24);
    const u64 *keys = osk_sky_texture_keys(st.payload.data());
    CHECK(keys && keys[0] == osk_path_key("textures/sky/a.dds") && keys[1] == osk_path_key("textures/sky/b.dds"));
    CHECK(osk_sky_texture_keys(r.payload.data()) == nullptr); // a cloud payload has none
    OskSkyHeader hb = h;
    hb.texture_offset = (h.total_size & ~7u) - 8u; // one key short
    bad = st.payload;
    std::memcpy(bad.data(), &hb, sizeof hb);
    CHECK(osk_sky_validate(bad.data(), (u32)bad.size()) == -10);
    hb.texture_offset = h.texture_offset + 4; // misaligned
    std::memcpy(bad.data(), &hb, sizeof hb);
    CHECK(osk_sky_validate(bad.data(), (u32)bad.size()) == -10);
    hb.texture_offset = 8; // inside the header
    std::memcpy(bad.data(), &hb, sizeof hb);
    CHECK(osk_sky_validate(bad.data(), (u32)bad.size()) == -10);
    sky.geoms[1].mat.sky_source.clear();
    SkyBuildResult st2;
    CHECK(!sky_build_stars(sky, 0, st2, err) && err.find("texture") != std::string::npos);
    sky.geoms[1].mat.sky_source = "textures/a.dds";
    for (u32 k = 0; k < OSK_SKY_MAX_STAR_LAYERS; k++) sky.geoms.push_back(sky.geoms[1]);
    SkyBuildResult st3;
    CHECK(!sky_build_stars(sky, 0, st3, err)); // more layers than the renderer draws
    CHECK(std::strcmp(osk_sky_moon_texture(0, 0), "textures/sky/masser_full.dds") == 0);
    CHECK(std::strcmp(osk_sky_moon_texture(1, 12), "textures/sky/secunda_new.dds") == 0); // phase wraps at 8

    std::printf("sky_test: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
