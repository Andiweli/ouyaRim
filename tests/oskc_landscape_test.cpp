// B6 landscape converter tests (contract v1.4): tree LOD (.btt/.lst -> OSKB, LOD kind 2), XESP enable parents,
// WATR -> OSKQ water table + cell water_form_id, GRAS/LTEX -> OSKG grass description. Synthetic data only.
#include "oskc_world_builders.h"
#include "landscape_convert.h"
#include "world_convert.h"

#include <osk/hash.h>
#include <osk/landscape.h>
#include <osk/pak.h>
#include <osk/world.h>

#include <cstdio>
#include <map>
#include <memory>

using namespace osk;

// ---- synthetic tree LOD files (layout measured on Skyrim LE, see tools/oskc/B6_FORMAT_NOTES.md) ----
static Bytes make_lst() {
    Bytes b;
    put(b, (u32)2);
    for (u32 i = 0; i < 2; i++) {
        put(b, i);                   // index
        put(b, 500.f + i * 100.f);   // width
        put(b, 1500.f + i * 500.f);  // height
        put(b, 0.25f * i); put(b, 0.f); put(b, 0.25f * i + 0.2f); put(b, 0.25f);  // uv min / max
        put(b, (u32)0);
    }
    return b;
}
static void btt_inst(Bytes &b, f32 x, f32 y, f32 z, f32 rot, f32 scale, u32 ref) {
    put(b, x); put(b, y); put(b, z); put(b, rot); put(b, scale); put(b, ref); put(b, (u32)0); put(b, (u32)0xDEADBEEF);
}
static Bytes make_btt() {
    // block 4.0.-4 covers cells x 0..3, y -4..-1
    Bytes b;
    put(b, (u32)3);
    put(b, (u32)1); put(b, (u32)2);  // type 1, 2 instances (cells (1,-1) and (0,-4))
    btt_inst(b, 4096 + 100, -4096 + 100, 50, (f32)M_PI, 1.25f, 0x900);
    btt_inst(b, 10, -4 * 4096 + 10, 70, -0.5f, 0.75f, 0x901);
    put(b, (u32)0); put(b, (u32)1);  // type 0, 1 instance in cell (1,-1)
    btt_inst(b, 4096 + 300, -4096 + 300, 60, 0.f, 1.f, 0x902);
    put(b, (u32)7); put(b, (u32)1);  // type 7 is not in the .lst -> dropped
    btt_inst(b, 4096 + 400, -4096 + 400, 60, 0.f, 1.f, 0x903);
    return b;
}

static Bytes watr_dnam() {
    Bytes d(228, 0);
    auto f = [&](u32 off, f32 v) { std::memcpy(d.data() + off, &v, 4); };
    f(16, 1021.f);   // sun specular power
    f(20, 0.8f);     // reflectivity
    f(24, 0.05f);    // fresnel
    f(32, 10.f); f(36, 110.f);  // fog above near/far
    const u8 cols[12] = {37, 52, 37, 0, 5, 16, 5, 0, 103, 122, 117, 0};
    std::memcpy(d.data() + 40, cols, 12);
    d[52] = 42;      // texture blend
    f(96, 300.f);    // noise falloff
    f(100, 270.f); f(104, 210.f); f(108, 225.f);  // wind dir
    f(112, 0.02f); f(116, 0.01f); f(120, 0.1f);   // wind speed
    f(132, 0.93f);   // fog above amount
    f(140, 0.9f); f(144, -500.f); f(148, 1600.f); // under water fog amount / near / far
    f(152, 9.f); f(156, 500.f); f(164, 10000.f); f(168, 10.f);
    f(172, 1920.f); f(176, 6703.f); f(180, 488.f);
    f(184, 0.7f); f(188, 0.63f); f(192, 0.47f);
    f(196, 0.34f); f(200, 1.5f); f(204, 3.2f);
    f(208, 0.9f); f(212, 0.5f); f(216, 0.1f); f(220, 0.2f);
    f(224, 2.5f);
    return d;
}

static Bytes make_plugin() {
    Bytes gras_data(32, 0);
    gras_data[0] = 32; gras_data[1] = 0; gras_data[2] = 45;
    u16 ufw = 390; std::memcpy(gras_data.data() + 4, &ufw, 2);
    u32 wm = 2; std::memcpy(gras_data.data() + 8, &wm, 4);
    f32 fl[4] = {30.f, 0.38f, 0.2f, 350.f};
    std::memcpy(gras_data.data() + 12, fl, 16);
    gras_data[28] = 0x6;
    Bytes obnd;
    for (s16 v : {(s16)-10, (s16)-11, (s16)0, (s16)10, (s16)11, (s16)40}) put(obnd, v);
    Bytes gras = group(label_tag("GRAS"), 0,
                       record("GRAS", 0, 0x400, cat({sub("EDID", zs("FieldGrass01")), sub("OBND", obnd),
                                                    sub("MODL", zs("Landscape\\Grass\\FieldGrass01.nif")), sub("DATA", gras_data)})));
    Bytes txst = group(label_tag("TXST"), 0,
                       cat({record("TXST", 0, 0x201, sub("TX00", zs("Landscape\\Grass01.dds"))),
                            record("TXST", 0, 0x203, sub("TX00", zs("Landscape\\Dirt01.dds")))}));
    Bytes ltex = group(label_tag("LTEX"), 0,
                       cat({record("LTEX", 0, 0x200, cat({sub("TNAM", pod((u32)0x201)), sub("GNAM", pod((u32)0x400)), sub("GNAM", pod((u32)0x401))})),
                            record("LTEX", 0, 0x202, sub("TNAM", pod((u32)0x203)))}));  // no grass
    Bytes watr = group(label_tag("WATR"), 0,
                       cat({record("WATR", 0, 0x18, cat({sub("EDID", zs("DefaultWater")), sub("ANAM", Bytes{30}), sub("FNAM", Bytes{0}),
                                                         sub("DNAM", watr_dnam()), sub("NAM0", floats({0.2f, 0.2f, 0.f})),
                                                         sub("NAM1", floats({0.f, 0.f, 0.f})), sub("NAM2", zs("Water\\DefaultWater.dds")),
                                                         sub("NAM3", zs("Water\\DefaultWater.dds")), sub("NAM4", zs("Water\\Noise3.dds"))})),
                            record("WATR", 0, 0x19, cat({sub("EDID", zs("CreekWater")), sub("ANAM", Bytes{0}), sub("FNAM", Bytes{1})}))}));
    Bytes stat = group(label_tag("STAT"), 0, record("STAT", 0, 0x100, sub("MODL", zs("Architecture\\Test\\House.nif"))));

    // LAND: quadrant 0 base = grass LTEX 0x200; quadrant 1 base = dirt (no grass) + one grass layer
    Bytes vhgt;
    put(vhgt, 0.0f);
    vhgt.resize(4 + 33 * 33 + 3, 0);
    auto btxt = [](u32 l, u8 q) { Bytes b; put(b, l); b.push_back(q); b.push_back(0); put(b, (s16)-1); return sub("BTXT", b); };
    auto atxt = [](u32 l, u8 q, u16 layer) { Bytes b; put(b, l); b.push_back(q); b.push_back(0); put(b, layer); return sub("ATXT", b); };
    Bytes vt;
    for (u16 v = 0; v < 289; v++) { put(vt, v); put(vt, (u16)0); put(vt, 0.5f); }
    Bytes land = record("LAND", 0, 0x605, cat({sub("DATA", pod((u32)0x1)), sub("VHGT", vhgt), btxt(0x200, 0), btxt(0x202, 1),
                                                atxt(0x200, 1, 0), sub("VTXT", vt), btxt(0x202, 2), btxt(0x202, 3)}));
    auto xesp = [](u32 parent, u8 flags) { Bytes b; put(b, parent); b.push_back(flags); b.insert(b.end(), 3, 0); return sub("XESP", b); };
    Bytes r1 = record("REFR", 0, 0x601, cat({sub("NAME", pod((u32)0x100)), sub("DATA", floats({4096 + 100, -4096 + 100, 0, 0, 0, 0}))}));
    Bytes r2 = record("REFR", 0, 0x602, cat({sub("NAME", pod((u32)0x100)), sub("DATA", floats({4096 + 200, -4096 + 200, 0, 0, 0, 0})),
                                             xesp(0x601, 0x01)}));  // parent in the same cell, opposite
    Bytes r3 = record("REFR", 0, 0x603, cat({sub("NAME", pod((u32)0x100)), sub("DATA", floats({4096 + 300, -4096 + 300, 0, 0, 0, 0})),
                                             xesp(0x7777, 0x02)}));  // parent elsewhere, pop-in
    Bytes cell = record("CELL", 0, 0x600, cat({sub("EDID", zs("WaterCell")), sub("DATA", pod((u16)0x2)),
                                               sub("XCLC", cat({pod((s32)1), pod((s32)-1), pod((u32)0)})), sub("XCLW", pod(5.0f)),
                                               sub("XCWT", pod((u32)0x19))}));
    Bytes cell2 = record("CELL", 0, 0x610, cat({sub("DATA", pod((u16)0x2)), sub("XCLC", cat({pod((s32)0), pod((s32)-1), pod((u32)0)}))}));
    Bytes block = group(grid_label(0, -1), esm::GRP_EXTERIOR_BLOCK,
                        group(grid_label(0, -1), esm::GRP_EXTERIOR_SUBBLOCK,
                              cat({cell, group(0x600, esm::GRP_CELL_CHILDREN, group(0x600, esm::GRP_CELL_TEMPORARY, cat({r1, r2, r3, land}))),
                                   cell2})));
    Bytes wrld = record("WRLD", 0, 0x3C, cat({sub("EDID", zs("Tamriel")), sub("DNAM", floats({-2048.f, -100.f})), sub("NAM2", pod((u32)0x18)),
                                              sub("NAM3", pod((u32)0x18)), sub("NAM4", pod(-50.f))}));
    Bytes wgroup = group(label_tag("WRLD"), 0, cat({wrld, group(0x3C, esm::GRP_WORLD_CHILDREN, block)}));
    return cat({tes4(esm::REC_MASTER, {}), gras, txst, ltex, watr, stat, wgroup});
}

static const world::Payload *find(const world::Result &r, u64 key) {
    for (const auto &p : r.payloads) if (p.key == key) return &p;
    return nullptr;
}

static void test_parsers() {
    std::vector<landscape::LstEntry> lst;
    Bytes l = make_lst();
    CHECK(landscape::parse_lst(l.data(), l.size(), lst));
    CHECK(lst.size() == 2 && lst[1].index == 1);
    CHECK_NEAR(lst[1].width, 600.f, 0);
    CHECK_NEAR(lst[1].uv_max[0], 0.45f, 1e-6);
    CHECK(!landscape::parse_lst(l.data(), l.size() - 1, lst));
    std::vector<landscape::BttInstance> in;
    Bytes b = make_btt();
    CHECK(landscape::parse_btt(b.data(), b.size(), in));
    CHECK(in.size() == 4 && in[0].type == 1 && in[2].type == 0 && in[3].type == 7);
    CHECK(in[1].ref_form_id == 0x901);
    CHECK_NEAR(in[0].scale, 1.25f, 0);
    Bytes bad = b;
    bad.push_back(0);
    CHECK(!landscape::parse_btt(bad.data(), bad.size(), in));  // trailing byte
    CHECK(!landscape::parse_btt(b.data(), b.size() - 4, in));

    // payload
    landscape::TreeLodStats st;
    std::vector<u8> out;
    CHECK(landscape::parse_btt(b.data(), b.size(), in));
    CHECK(landscape::parse_lst(l.data(), l.size(), lst));  // the failed parse above cleared it
    CHECK(landscape::build_treelod_payload(lst, in, 0x3C, 4, 0, -4, 0x1234, out, st));
    const OskTreeLodHeader *h = (const OskTreeLodHeader *)out.data();
    CHECK(h->magic == OSK_TREELOD_MAGIC && h->version == OSK_TREELOD_VERSION && h->level == 4 && h->grid_x == 0 && h->grid_y == -4);
    CHECK(h->atlas_key == 0x1234 && h->world_form_id == 0x3C);
    CHECK(h->instance_count == 3 && st.unknown_type == 1 && h->type_count == 2 && h->cell_count == 2);
    CHECK((h->type_offset & 15) == 0 && (h->instance_offset & 15) == 0 && (h->ref_offset & 15) == 0 && (h->cell_offset & 15) == 0);
    const OskTreeLodType *ty = (const OskTreeLodType *)(out.data() + h->type_offset);
    const OskTreeLodInstance *ti = (const OskTreeLodInstance *)(out.data() + h->instance_offset);
    const u32 *refs = (const u32 *)(out.data() + h->ref_offset);
    const OskTreeLodCell *cells = (const OskTreeLodCell *)(out.data() + h->cell_offset);
    // cells sorted by (y, x): (0,-4) first, then (1,-1) with 2 instances sorted by local type
    CHECK(cells[0].grid_x == 0 && cells[0].grid_y == -4 && cells[0].first == 0 && cells[0].count == 1);
    CHECK(cells[1].grid_x == 1 && cells[1].grid_y == -1 && cells[1].first == 1 && cells[1].count == 2);
    CHECK(refs[0] == 0x901 && ty[ti[0].type].lst_index == 1);
    CHECK_NEAR(ti[0].scale_q, 48, 0);                  // 0.75 * 64
    CHECK(ti[0].rot == (u8)std::lround((2 * M_PI - 0.5) * 256 / (2 * M_PI)));  // -0.5 rad wraps
    CHECK(refs[1] == 0x900 && ti[1].rot == 128 && ti[1].scale_q == 80);  // pi, 1.25
    CHECK(refs[2] == 0x902 && ty[ti[2].type].lst_index == 0);
    CHECK_NEAR(ty[ti[1].type].height, 2000.f, 0);
    CHECK_NEAR(h->bounds_max[2], 50 + 2000.f * 1.25f, 1e-3);  // tallest: type 1 at scale 1.25 from z 50
    CHECK_NEAR(h->bounds_min[2], 50.f, 0);
    CHECK(osk_treelod_key(0x3C, 4, 0, -4) == osk_synth_key(OSK_ASSET_WORLD, 0x3C, OSK_TREELOD_KIND + 4, 0xFFFC0000u));
}

static void test_world() {
    std::unique_ptr<esm::LoadOrder> lo(new esm::LoadOrder);
    std::string err;
    CHECK(lo->add_bytes("Base.esm", make_plugin(), &err));
    CHECK(lo->build(&err));
    world::Options opt;
    opt.min_x = 0; opt.max_x = 1; opt.min_y = -1; opt.max_y = -1;
    opt.archive_files = {"meshes/terrain/tamriel/trees/tamriel.lst", "meshes/terrain/tamriel/trees/tamriel.4.0.-4.btt",
                         "meshes/terrain/tamriel/trees/tamriel.4.200.200.btt",  // outside the margin
                         "textures/terrain/tamriel/trees/tamrieltreelod.dds"};
    std::map<std::string, Bytes> files = {{"meshes/terrain/tamriel/trees/tamriel.lst", make_lst()},
                                          {"meshes/terrain/tamriel/trees/tamriel.4.0.-4.btt", make_btt()}};
    int reads = 0;
    opt.read_archive = [&](const std::string &p, std::vector<u8> &o) {
        reads++;
        auto it = files.find(p);
        if (it == files.end()) return false;
        o = it->second;
        return true;
    };
    world::Result res;
    bool ok = world::convert_world(*lo, opt, res, &err);
    if (!ok) std::printf("convert error: %s\n", err.c_str());
    CHECK(ok);
    if (!ok) return;
    CHECK(reads == 2);  // .lst + the in-margin block only

    // tree LOD: world index entry kind 2 -> OSKB payload
    const world::Payload *wi = find(res, osk_synth_key(OSK_ASSET_WORLD, 0x3C, 0, 0));
    CHECK(wi != nullptr);
    if (!wi) return;
    const OskWorldHeader *wh = (const OskWorldHeader *)wi->bytes.data();
    const OskWorldLodEntry *le = (const OskWorldLodEntry *)(wi->bytes.data() + wh->lod_offset);
    int kind2 = 0;
    for (u32 i = 0; i < wh->lod_count; i++)
        if (le[i].kind == 2) {
            kind2++;
            CHECK(le[i].level == 4 && le[i].grid_x == 0 && le[i].grid_y == -4);
            CHECK(le[i].mesh_key == osk_treelod_key(0x3C, 4, 0, -4));
        }
    CHECK(kind2 == 1);
    const world::Payload *tb = find(res, osk_treelod_key(0x3C, 4, 0, -4));
    CHECK(tb && tb->type == OSK_ASSET_WORLD);
    if (tb) CHECK(((const OskTreeLodHeader *)tb->bytes.data())->atlas_key == osk_path_key("textures/terrain/tamriel/trees/tamrieltreelod.dds"));
    CHECK(res.textures.count("textures/terrain/tamriel/trees/tamrieltreelod.dds") == 1);
    CHECK(res.tree_lod_blocks == 1 && res.tree_lod_instances == 3);

    // cell (1,-1): XESP table + water type override
    const world::Payload *cp = find(res, osk_synth_key(OSK_ASSET_CELL, 0x3C, 1, (u32)-1));
    CHECK(cp != nullptr);
    if (!cp) return;
    const OskCellHeader *ch = (const OskCellHeader *)cp->bytes.data();
    CHECK(ch->water_form_id == 0x19 && (ch->flags & OSK_CELLF_HAS_WATER));
    CHECK(ch->enable_parent_count == 2 && (ch->enable_parent_offset & 15) == 0);
    CHECK(ch->enable_parent_offset + 2 * sizeof(OskCellEnableParent) <= cp->bytes.size());
    const OskCellRef *refs = (const OskCellRef *)(cp->bytes.data() + ch->ref_offset);
    const OskCellEnableParent *ep = (const OskCellEnableParent *)(cp->bytes.data() + ch->enable_parent_offset);
    CHECK(refs[ep[0].ref_index].form_id == 0x602 && ep[0].parent_form_id == 0x601 && ep[0].flags == OSK_ENABLE_PARENT_OPPOSITE);
    CHECK(ep[0].parent_ref_index != 0xFFFFFFFFu && refs[ep[0].parent_ref_index].form_id == 0x601);
    CHECK(refs[ep[1].ref_index].form_id == 0x603 && ep[1].parent_form_id == 0x7777 && ep[1].flags == OSK_ENABLE_PARENT_POP_IN);
    CHECK(ep[1].parent_ref_index == 0xFFFFFFFFu);
    CHECK((refs[ep[0].ref_index].flags & OSK_REFF_ENABLE_PARENT) && !(refs[0].flags & OSK_REFF_ENABLE_PARENT));
    CHECK(res.enable_parents == 2);
    // cell (0,-1) without XCWT uses the world default (NAM2)
    const world::Payload *cp2 = find(res, osk_synth_key(OSK_ASSET_CELL, 0x3C, 0, (u32)-1));
    CHECK(cp2 && ((const OskCellHeader *)cp2->bytes.data())->water_form_id == 0x18);
    if (cp2) CHECK(((const OskCellHeader *)cp2->bytes.data())->enable_parent_count == 0);

    // water table
    const world::Payload *wp = find(res, osk_water_table_key(0x3C));
    CHECK(wp && wp->type == OSK_ASSET_WORLD);
    if (wp) {
        const OskWaterHeader *h = (const OskWaterHeader *)wp->bytes.data();
        CHECK(h->magic == OSK_WATER_MAGIC && h->default_water_form_id == 0x18 && h->lod_water_form_id == 0x18);
        CHECK_NEAR(h->lod_water_height, -50.f, 0);
        CHECK_NEAR(h->default_water_height, -100.f, 0);
        CHECK(h->type_count == 2);
        const OskWaterType *t = (const OskWaterType *)(wp->bytes.data() + h->type_offset);
        CHECK(t[0].form_id == 0x18 && t[1].form_id == 0x19);  // sorted
        CHECK(std::string(t[0].editor_id) == "DefaultWater" && t[0].opacity == 30 && t[0].texture_blend == 42);
        CHECK(t[0].shallow_color[0] == 37 && t[0].deep_color[1] == 16 && t[0].reflection_color[2] == 117);
        CHECK_NEAR(t[0].fog_above_near, 10.f, 0); CHECK_NEAR(t[0].fog_above_far, 110.f, 0); CHECK_NEAR(t[0].fog_above_amount, 0.93f, 1e-6);
        CHECK_NEAR(t[0].fog_under_amount, 0.9f, 1e-6); CHECK_NEAR(t[0].fog_under_near, -500.f, 0); CHECK_NEAR(t[0].fog_under_far, 1600.f, 0);
        CHECK_NEAR(t[0].reflectivity, 0.8f, 1e-6); CHECK_NEAR(t[0].fresnel, 0.05f, 1e-6);
        CHECK_NEAR(t[0].sun_specular_power, 1021.f, 0); CHECK_NEAR(t[0].sun_specular_magnitude, 3.2f, 1e-6);
        CHECK_NEAR(t[0].sun_sparkle_power, 2.5f, 0); CHECK_NEAR(t[0].sun_sparkle_magnitude, 1.5f, 0);
        CHECK_NEAR(t[0].specular_power, 500.f, 0); CHECK_NEAR(t[0].specular_radius, 10000.f, 0); CHECK_NEAR(t[0].specular_brightness, 10.f, 0);
        CHECK_NEAR(t[0].refraction_magnitude, 9.f, 0); CHECK_NEAR(t[0].reflection_magnitude, 0.34f, 1e-6);
        CHECK_NEAR(t[0].noise_falloff, 300.f, 0);
        CHECK_NEAR(t[0].depth[0], 0.9f, 1e-6); CHECK_NEAR(t[0].depth[3], 0.2f, 1e-6);
        CHECK_NEAR(t[0].noise_uv_scale[1], 6703.f, 0); CHECK_NEAR(t[0].noise_amplitude[2], 0.47f, 1e-6);
        CHECK_NEAR(t[0].noise_wind_dir[0], 270.f, 0); CHECK_NEAR(t[0].noise_wind_speed[2], 0.1f, 1e-6);
        CHECK_NEAR(t[0].linear_velocity[0], 0.2f, 1e-6);
        CHECK(t[0].noise_texture_key[0] == osk_path_key("textures/water/defaultwater.dds"));
        CHECK(t[0].noise_texture_key[2] == osk_path_key("textures/water/noise3.dds"));
        CHECK(t[1].opacity == 0 && (t[1].flags & OSK_WATERF_CAUSES_DAMAGE) && t[1].noise_texture_key[0] == 0);
    }
    CHECK(res.textures.count("textures/water/defaultwater.dds") == 1 && res.textures.count("textures/water/noise3.dds") == 1);

    // grass: LTEX 0x200 lists GRAS 0x400 (exists) + 0x401 (missing); cell (1,-1) quadrant 0 base and quadrant 1 layer 1
    const world::Payload *gp = find(res, osk_grass_table_key(0x3C));
    CHECK(gp && gp->type == OSK_ASSET_WORLD);
    if (gp) {
        const OskGrassHeader *h = (const OskGrassHeader *)gp->bytes.data();
        CHECK(h->magic == OSK_GRASS_MAGIC && h->type_count == 1 && h->set_count == 1 && h->list_count == 1 && h->cell_count == 1);
        CHECK(h->terrain_world_form_id == 0x3C);
        CHECK_NEAR(h->recommended_spacing, opt.grass_spacing, 0);
        const OskGrassType *g = (const OskGrassType *)(gp->bytes.data() + h->type_offset);
        CHECK(g->form_id == 0x400 && g->density == 32 && g->max_slope == 45 && g->units_from_water == 390 && g->water_mode == 2);
        CHECK(g->flags == (OSK_GRASSF_UNIFORM_SCALE | OSK_GRASSF_FIT_TO_SLOPE));
        CHECK_NEAR(g->position_range, 30.f, 0); CHECK_NEAR(g->height_range, 0.38f, 1e-6); CHECK_NEAR(g->wave_period, 350.f, 0);
        CHECK(g->bounds[0] == -10 && g->bounds[5] == 40);
        CHECK(g->mesh_key == osk_path_key("meshes/landscape/grass/fieldgrass01.nif"));
        CHECK(std::string(g->editor_id) == "FieldGrass01");
        const OskGrassSet *s = (const OskGrassSet *)(gp->bytes.data() + h->set_offset);
        CHECK(s->ltex_form_id == 0x200 && s->count == 1);
        const OskGrassCell *c = (const OskGrassCell *)(gp->bytes.data() + h->cell_offset);
        CHECK(c->grid_x == 1 && c->grid_y == -1 && c->seed == landscape::grass_cell_seed(0x3C, 1, -1));
        CHECK(c->set[0][0] == 0 && c->set[0][1] == OSK_GRASS_NONE);  // grass base, no layers
        CHECK(c->set[1][0] == OSK_GRASS_NONE && c->set[1][1] == 0);  // dirt base, grass layer
        CHECK(c->set[2][0] == OSK_GRASS_NONE && c->set[3][0] == OSK_GRASS_NONE);
    }
    CHECK(res.meshes.count("meshes/landscape/grass/fieldgrass01.nif") == 1);
    CHECK(res.report.find("GRAS not found 1") != std::string::npos);
}

static void test_sizes() {
    CHECK(sizeof(OskCellHeader) == 160 && offsetof(OskCellHeader, enable_parent_count) == 140);
    CHECK(sizeof(OskTreeLodHeader) == 96 && sizeof(OskWaterType) == 256 && sizeof(OskGrassCell) == 48);
}

int main() {
    test_parsers();
    test_world();
    test_sizes();
    std::printf("oskc_landscape_test: %d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
