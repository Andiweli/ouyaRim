// B4 host tests: Havok collision -> OSKH, and skinned NIF -> OSKM SKINNED. All inputs are synthesised
// in memory (tiny NIF byte buffers); no Bethesda data is read.
#include "collision.h"
#include "mesh.h"
#include "nif.h"
#include "skin.h"
#include "util.h"

#include <osk/collision.h>
#include <osk/skin.h>
#include <osk/anim.h>

extern "C" {
#include "game/collision.h"
}

#include <osk/hash.h>
#include <osk/mesh.h>

#include <array>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace oska;

static int g_fail = 0;
#define CHECK(c)                                                                  \
    do {                                                                          \
        if (!(c)) {                                                               \
            std::fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c);      \
            g_fail++;                                                             \
        }                                                                         \
    } while (0)
#define NEAR(a, b, eps) CHECK(std::fabs((double)(a) - (double)(b)) <= (eps))

struct W {
    std::vector<u8> b;
    template <class T> void put(T v) { const u8 *p = (const u8 *)&v; b.insert(b.end(), p, p + sizeof v); }
    void u8_(u8 v) { put(v); }
    void u16_(u16 v) { put(v); }
    void u32_(u32 v) { put(v); }
    void s32_(s32 v) { put(v); }
    void f(f32 v) { put(v); }
    void v4(f32 x, f32 y, f32 z, f32 w = 0) { f(x); f(y); f(z); f(w); }
    void zeros(size_t n) { b.insert(b.end(), n, 0); }
    void raw(const void *p, size_t n) { b.insert(b.end(), (const u8 *)p, (const u8 *)p + n); }
    void str(const std::string &s) { raw(s.data(), s.size()); }
    void sized(const std::string &s) { u32_((u32)s.size()); str(s); }
};

struct NifBuilder {
    std::vector<std::string> types, strings;
    struct Block { u16 type; std::vector<u8> data; };
    std::vector<Block> blocks;
    u16 type_index(const std::string &t) {
        for (size_t i = 0; i < types.size(); i++) if (types[i] == t) return (u16)i;
        types.push_back(t);
        return (u16)(types.size() - 1);
    }
    u32 sidx(const std::string &s) {
        for (size_t i = 0; i < strings.size(); i++) if (strings[i] == s) return (u32)i;
        strings.push_back(s);
        return (u32)(strings.size() - 1);
    }
    s32 reserve(const std::string &t) { blocks.push_back({type_index(t), {}}); return (s32)blocks.size() - 1; }
    s32 add(const std::string &t, const W &w) { blocks.push_back({type_index(t), w.b}); return (s32)blocks.size() - 1; }
    void set(s32 b, const W &w) { blocks[(size_t)b].data = w.b; }
    void net(W &w, const std::string &name) {
        w.u32_(sidx(name));
        w.u32_(0);
        w.s32_(-1);
    }
    void av(W &w, const std::string &name, const f32 t[3], f32 scale, s32 coll = -1, u32 flags = 0x0E) {
        net(w, name);
        w.u32_(flags);
        for (int i = 0; i < 3; i++) w.f(t[i]);
        const f32 I[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
        for (f32 v : I) w.f(v);
        w.f(scale);
        w.s32_(coll);
    }
    void node(W &w, const std::string &name, const f32 t[3], f32 scale, s32 coll, const std::vector<s32> &ch,
              u32 flags = 0x0E) {
        av(w, name, t, scale, coll, flags);
        w.u32_((u32)ch.size());
        for (s32 c : ch) w.s32_(c);
        w.u32_(0);
    }
    std::vector<u8> finish(s32 root) {
        W w;
        w.str("Gamebryo File Format, Version 20.2.0.7\n");
        w.u32_(0x14020007);
        w.u8_(1);
        w.u32_(12);
        w.u32_((u32)blocks.size());
        w.u32_(83);
        for (int i = 0; i < 3; i++) { w.u8_(1); w.u8_(0); }
        w.u16_((u16)types.size());
        for (auto &t : types) w.sized(t);
        for (auto &b : blocks) w.u16_(b.type);
        for (auto &b : blocks) w.u32_((u32)b.data.size());
        w.u32_((u32)strings.size());
        w.u32_(64);
        for (auto &s : strings) w.sized(s);
        w.u32_(0);
        for (auto &b : blocks) w.raw(b.data.data(), b.data.size());
        w.u32_(1);
        w.s32_(root);
        return w.b;
    }
};

// bhkRigidBody(T) with bhkRigidBodyCInfo2010 layout (bsver 83): shape @0, layer @4, translation @52,
// rotation @68, motion type @224; padded to a plausible size.
static s32 add_body(NifBuilder &nb, bool T, s32 shape, u8 layer, u8 motion, const f32 tr[3], const f32 q[4]) {
    W w;
    w.s32_(shape);
    w.u8_(layer); w.u8_(0); w.u16_(0);
    w.zeros(52 - w.b.size());
    w.v4(tr[0], tr[1], tr[2]);
    w.v4(q[0], q[1], q[2], q[3]);
    w.zeros(224 - w.b.size());
    w.u8_(motion);
    w.zeros(250 - w.b.size());
    return nb.add(T ? "bhkRigidBodyT" : "bhkRigidBody", w);
}

static s32 add_colobj(NifBuilder &nb, const std::string &type, s32 target, s32 body) {
    W w;
    w.s32_(target); w.u16_(1); w.s32_(body);
    if (type == "bhkBlendCollisionObject") { w.f(1); w.f(1); }
    return nb.add(type, w);
}

static const f32 kZero[3] = {0, 0, 0};
static const f32 kQId[4] = {0, 0, 0, 1};
static const u32 kMatStone = 0xDF02F237u, kMatWood = 500811281u;

// NIF with: root (translation 10,0,0) carrying
//  A) bhkCollisionObject -> bhkRigidBodyT (STATIC, fixed, translation (1,0,0) havok) -> MOPP -> CMS:
//     1 big triangle + 1 chunk (strip of 4 verts = 2 tris + 1 list tri), chunk transform = translate (0,0,1)
//  B) child node (translation 0,100,0) -> bhkCollisionObject -> bhkRigidBody (CLUTTER, dynamic) -> box (dropped)
//  C) child node -> bhkCollisionObject -> bhkRigidBody (STATIC, fixed) -> bhkConvexTransformShape(translate 0,0,2) -> box
//  D) child node -> bhkSPCollisionObject (truncated phantom: counted, never solid)
//  E) child node -> bhkRigidBody (STATIC) -> bhkPackedNiTriStripsShape (2 subshapes, 2nd = NONCOLLIDABLE)
static std::vector<u8> make_collision_nif() {
    NifBuilder nb;
    s32 root = nb.reserve("BSFadeNode");
    // A: CMS
    W cd;
    cd.u32_(17); cd.u32_(18); cd.u32_(0x3ffff); cd.u32_(0x1ffff);
    cd.f(0.01f);         // error (quantisation step, havok units)
    cd.v4(0, 0, 0); cd.v4(1, 1, 1);
    cd.u8_(0); cd.u8_(1);
    cd.u32_(0); cd.u32_(0); cd.u32_(0);
    cd.u32_(2);          // chunk materials
    cd.u32_(kMatStone); cd.u8_(0); cd.u8_(0); cd.u16_(0);
    cd.u32_(kMatWood); cd.u8_(0); cd.u8_(0); cd.u16_(0);
    cd.u32_(0);          // named materials
    cd.u32_(1);          // transforms: translate (0,0,1)
    cd.v4(0, 0, 1); cd.v4(0, 0, 0, 1);
    cd.u32_(3);          // big verts
    cd.v4(0, 0, 0); cd.v4(2, 0, 0); cd.v4(0, 2, 0);
    cd.u32_(1);          // big tris
    cd.u16_(0); cd.u16_(1); cd.u16_(2); cd.u32_(1 /* wood */); cd.u16_(0);
    cd.u32_(1);          // chunks
    cd.v4(5, 0, 0);      // chunk translation
    cd.u32_(0);          // material index -> stone
    cd.u16_(0xFFFF); cd.u16_(0);  // reference, transform index 0
    cd.u32_(5 * 3);      // 5 quantised verts
    const u16 q[5][3] = {{0, 0, 0}, {100, 0, 0}, {0, 100, 0}, {100, 100, 0}, {0, 0, 100}};
    for (auto &v : q) { cd.u16_(v[0]); cd.u16_(v[1]); cd.u16_(v[2]); }
    cd.u32_(7);          // indices: strip 0 1 2 3, then list 0 1 4
    for (u16 i : {0, 1, 2, 3, 0, 1, 4}) cd.u16_(i);
    cd.u32_(1); cd.u16_(4);  // one strip of length 4
    cd.u32_(0);          // welding
    cd.u32_(0);          // convex piece A
    s32 cmsd = nb.add("bhkCompressedMeshShapeData", cd);
    W cms;
    cms.s32_(root); cms.u32_(0); cms.f(0.005f); cms.f(0); cms.v4(1, 1, 1); cms.f(0.005f); cms.v4(1, 1, 1);
    cms.s32_(cmsd);
    s32 cmsb = nb.add("bhkCompressedMeshShape", cms);
    W mopp;
    mopp.s32_(cmsb); mopp.zeros(12); mopp.f(1); mopp.u32_(4); mopp.v4(0, 0, 0, 1); mopp.u8_(1); mopp.u32_(0);
    s32 moppb = nb.add("bhkMoppBvTreeShape", mopp);
    const f32 trA[3] = {1, 0, 0};
    s32 bodyA = add_body(nb, true, moppb, SKL_STATIC, kMotionFixed, trA, kQId);
    s32 colA = add_colobj(nb, "bhkCollisionObject", root, bodyA);

    auto box_shape = [&](f32 hx, f32 hy, f32 hz, u32 mat) {
        W w;
        w.u32_(mat); w.f(0.05f); w.zeros(8); w.f(hx); w.f(hy); w.f(hz); w.f(0);
        return nb.add("bhkBoxShape", w);
    };
    std::vector<s32> children;
    // B: dynamic clutter box (dropped)
    {
        s32 n = nb.reserve("NiNode");
        s32 body = add_body(nb, false, box_shape(1, 1, 1, kMatWood), SKL_CLUTTER, kMotionBoxInertia, kZero, kQId);
        s32 co = add_colobj(nb, "bhkCollisionObject", n, body);
        const f32 t[3] = {0, 100, 0};
        W w;
        nb.node(w, "ClutterNode", t, 1, co, {});
        nb.set(n, w);
        children.push_back(n);
    }
    // C: static box through a convex transform (translation 0,0,2 havok)
    {
        s32 n = nb.reserve("NiNode");
        s32 bx = box_shape(1, 2, 3, kMatStone);
        W ct;
        ct.s32_(bx); ct.u32_(0); ct.f(0.05f); ct.zeros(8);
        const f32 m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 2, 1};  // column-major, translation in last column
        for (f32 v : m) ct.f(v);
        s32 ctb = nb.add("bhkConvexTransformShape", ct);
        s32 body = add_body(nb, false, ctb, SKL_STATIC, kMotionFixed, kZero, kQId);
        s32 co = add_colobj(nb, "bhkCollisionObject", n, body);
        W w;
        nb.node(w, "BoxNode", kZero, 1, co, {});
        nb.set(n, w);
        children.push_back(n);
    }
    // D: phantom
    {
        s32 n = nb.reserve("NiNode");
        W ph;
        ph.s32_(-1); ph.zeros(40);
        s32 phb = nb.add("bhkSimpleShapePhantom", ph);
        s32 co = add_colobj(nb, "bhkSPCollisionObject", n, phb);
        W w;
        nb.node(w, "Trigger", kZero, 1, co, {});
        nb.set(n, w);
        children.push_back(n);
    }
    // E: packed tri strips, 2 subshapes; subshape 1 is NONCOLLIDABLE
    {
        s32 n = nb.reserve("NiNode");
        W pd;
        pd.u32_(2);
        pd.u16_(0); pd.u16_(1); pd.u16_(2); pd.u16_(0);
        pd.u16_(3); pd.u16_(4); pd.u16_(5); pd.u16_(0);
        pd.u32_(6);
        pd.u8_(0);
        const f32 v[6][3] = {{0, 0, -1}, {1, 0, -1}, {0, 1, -1}, {0, 0, -2}, {1, 0, -2}, {0, 1, -2}};
        for (auto &p : v) { pd.f(p[0]); pd.f(p[1]); pd.f(p[2]); }
        pd.u16_(2);
        pd.u8_(0); pd.u8_(0); pd.u16_(0); pd.u32_(3); pd.u32_(kMatWood);
        pd.u8_(SKL_NONCOLLIDABLE); pd.u8_(0); pd.u16_(0); pd.u32_(3); pd.u32_(kMatStone);
        s32 pdb = nb.add("hkPackedNiTriStripsData", pd);
        W ps;
        ps.u32_(0); ps.u32_(0); ps.f(0.1f); ps.u32_(0); ps.v4(1, 1, 1); ps.f(0.1f); ps.v4(1, 1, 1); ps.s32_(pdb);
        s32 psb = nb.add("bhkPackedNiTriStripsShape", ps);
        s32 body = add_body(nb, false, psb, SKL_STATIC, kMotionFixed, kZero, kQId);
        s32 co = add_colobj(nb, "bhkCollisionObject", n, body);
        W w;
        nb.node(w, "Packed", kZero, 1, co, {});
        nb.set(n, w);
        children.push_back(n);
    }
    const f32 rootT[3] = {10, 0, 0};
    W r;
    nb.node(r, "Root", rootT, 1, colA, children);
    nb.set(root, r);
    return nb.finish(root);
}

static bool tri_has_vertex(const ColSoup &s, size_t t, f32 x, f32 y, f32 z, f32 eps) {
    for (int k = 0; k < 3; k++) {
        const f32 *p = &s.verts[(t * 3 + k) * 3];
        if (std::fabs(p[0] - x) <= eps && std::fabs(p[1] - y) <= eps && std::fabs(p[2] - z) <= eps) return true;
    }
    return false;
}

static void test_collision_extract() {
    std::vector<u8> nifb = make_collision_nif();
    NifFile nif;
    NifParseOptions po;
    po.collision = true;
    std::string err;
    CHECK(nif_parse(nifb.data(), nifb.size(), po, nif, err));
    CHECK(nif.collisions.size() == 5);
    ColSoup soup;
    ColStats st;
    ColOptions opt;
    CHECK(extract_collision(nif, nifb.data(), nifb.size(), opt, soup, st, err));
    CHECK(st.size_mismatch == 0);
    for (auto &m : st.size_mismatch_types) std::fprintf(stderr, "  mismatch %s\n", m.c_str());
    // A: 1 big + 3 chunk tris; B: 12 dropped; C: 12; E: 1 kept + 1 dropped
    CHECK(st.layer_tris_dropped[SKL_CLUTTER] == 12);
    CHECK(st.layer_tris_dropped[SKL_NONCOLLIDABLE] == 1);
    CHECK(soup.material.size() == 4 + 12 + 1);
    CHECK(st.phantoms == 1);
    // D's phantom block is truncated (no transform): counted, reported, never solid (full phantoms:
    // test_collision_phantoms)
    CHECK(st.unsupported["bhkSimpleShapePhantom"] == 1 && st.phantom_tris == 0 && soup.phantom_layer.empty());
    const f32 S = kHavokScale, e = 1e-3f;
    // big tri: havok (0,0,0),(2,0,0),(0,2,0) + body translation (1,0,0) havok, the root's own +10 units not applied (T-ROOTXF: the
    // reference's transform replaces it)
    CHECK(soup.material[0] == kMatWood);
    CHECK(tri_has_vertex(soup, 0, S * 1, 0, 0, e));
    CHECK(tri_has_vertex(soup, 0, S * 3, 0, 0, e));
    CHECK(tri_has_vertex(soup, 0, S * 1, S * 2, 0, e * 10));
    // chunk vert 3 = (100,100,0)*0.01 + (5,0,0) + transform (0,0,1) = (6,1,1) havok, + body (1,0,0)
    bool found = false;
    for (size_t t = 1; t < 4; t++) found |= tri_has_vertex(soup, t, S * 7, S * 1, S * 1, e * 10);
    CHECK(found);
    CHECK(soup.material[1] == kMatStone);
    // strip winding: tri 1 = (0,1,2), tri 2 = (2,1,3) (odd swapped) -> both CCW about +Z
    for (size_t t = 1; t <= 2; t++) {
        const f32 *a = &soup.verts[t * 9], *b = a + 3, *c = a + 6;
        f32 nz = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]);
        CHECK(nz > 0);
    }
    // C: box half extents (1,2,3) havok, centred at (0,0,2) havok: z in [-1, 5] havok
    f32 zmin = 1e30f, zmax = -1e30f, ymax = -1e30f;
    for (size_t t = 4; t < 16; t++)
        for (int k = 0; k < 3; k++) {
            zmin = std::min(zmin, soup.verts[(t * 3 + k) * 3 + 2]);
            zmax = std::max(zmax, soup.verts[(t * 3 + k) * 3 + 2]);
            ymax = std::max(ymax, soup.verts[(t * 3 + k) * 3 + 1]);
        }
    NEAR(zmin, -1 * S, 1e-2);
    NEAR(zmax, 5 * S, 1e-2);
    NEAR(ymax, 2 * S, 1e-2);
    // E: packed subshape 0 at z = -1 havok, wood
    CHECK(soup.material[16] == kMatWood);
    CHECK(tri_has_vertex(soup, 16, 0, 0, -S, e * 10));

    // everything with --layers all and --keep-dynamic
    ColSoup all;
    ColStats st2;
    ColOptions o2;
    o2.solid_layers = ~0ull;
    o2.keep_dynamic = true;
    CHECK(extract_collision(nif, nifb.data(), nifb.size(), o2, all, st2, err));
    CHECK(all.material.size() == 4 + 12 + 12 + 2);
}

static void test_collision_payload_runtime() {
    std::vector<u8> nifb = make_collision_nif();
    std::vector<u8> payload;
    ColStats st;
    std::string err;
    CHECK(convert_collision(nifb.data(), nifb.size(), ColOptions(), payload, st, err));
    CHECK(!payload.empty());
    CHECK(st.parts == 1);
    CHECK(st.out_tris == 17);
    std::vector<u32> al((payload.size() + 3) / 4);
    std::memcpy(al.data(), payload.data(), payload.size());
    const u8 *p = (const u8 *)al.data();
    u32 tris = 0;
    std::string v = validate_oskh(p, payload.size(), &tris);
    if (!v.empty()) std::fprintf(stderr, "  validate: %s\n", v.c_str());
    CHECK(v.empty());
    CHECK(tris == 17);
    const OskColShape *s = (const OskColShape *)p;
    CHECK(s->magic == OSK_COLSHAPE_MAGIC);
    const OskColShapeExt *x = (const OskColShapeExt *)(p + s->ext_offset);
    CHECK(x->magic == OSK_COLEXT_MAGIC && x->part_count == 1 && x->next_part_offset == 0);
    CHECK(x->material_count == 2);
    CHECK(x->layer_mask_lo == (1u << SKL_STATIC));
    // per-triangle materials survive the BVH reordering: the big triangle (z == 0 plane at x > 10+S) is wood
    const u32 *mats = (const u32 *)(p + x->material_offset);
    const u8 *tm = p + x->tri_material_offset;
    const f32 *vv = (const f32 *)(p + s->vert_offset);
    const u16 *ii = (const u16 *)(p + s->index_offset);
    int wood = 0;
    for (u32 t = 0; t < s->tri_count; t++) {
        u32 m = mats[tm[t]];
        f32 cz = 0;
        for (int k = 0; k < 3; k++) cz += vv[ii[t * 3 + k] * 3 + 2];
        if (m == kMatWood) {
            wood++;
            CHECK(cz < 0 || std::fabs(cz) < 1e-3f);  // big tri (z = 0) or packed tri (z = -S)
        }
    }
    CHECK(wood == 2);

    // in place in F's runtime world: ray straight down at the big triangle (instance at world x+1000)
    OskCollisionConfig cfg = {4, 16, 64};
    std::vector<u8> wmem(osk_collision_world_size(&cfg));
    OskCollisionWorld *w = osk_collision_world_init(wmem.data(), wmem.size(), &cfg);
    CHECK(w != nullptr);
    if (!w) return;
    const f32 world[12] = {1, 0, 0, 1000, 0, 1, 0, 0, 0, 0, 1, 0};
    CHECK(osk_collision_add_instance(w, s, world, 1, 7) > 0);
    const f32 S = kHavokScale;
    f32 o[3] = {1000 + S * 1.5f, S * 0.25f, 500}, d[3] = {0, 0, -1};
    OskRayHit hit;
    CHECK(osk_collision_raycast(w, o, d, 2000, &hit) == 1);
    NEAR(hit.point[2], 0, 1e-2);
    CHECK(hit.owner == 7);
    // box C top face at z = 5*S
    f32 o2[3] = {1000 + 10, 0, 1000};
    CHECK(osk_collision_raycast(w, o2, d, 2000, &hit) == 1);
    NEAR(hit.point[2], 5 * S, 1e-2);
}

static void test_collision_split_and_order() {
    // 30000 disjoint triangles = 90000 vertices -> 2 parts; material = (x bucket)
    ColSoup soup;
    for (u32 t = 0; t < 30000; t++) {
        f32 x = (f32)(t % 300) * 4, y = (f32)(t / 300) * 4;
        f32 v[9] = {x, y, 0, x + 1, y, 0, x, y + 1, 0};
        soup.verts.insert(soup.verts.end(), v, v + 9);
        soup.material.push_back(x < 600 ? 1u : 2u);
        soup.layer.push_back(SKL_STATIC);
    }
    std::vector<u8> payload;
    ColStats st;
    std::string err;
    CHECK(build_collision_payload(soup, payload, st, err));
    CHECK(st.parts == 2);
    std::vector<u32> al((payload.size() + 3) / 4);
    std::memcpy(al.data(), payload.data(), payload.size());
    const u8 *p = (const u8 *)al.data();
    u32 tris = 0;
    std::string v = validate_oskh(p, payload.size(), &tris);
    if (!v.empty()) std::fprintf(stderr, "  validate: %s\n", v.c_str());
    CHECK(v.empty());
    CHECK(tris == 30000);
    size_t off = 0;
    int parts = 0, bad = 0;
    for (;;) {
        const OskColShape *s = (const OskColShape *)(p + off);
        const OskColShapeExt *x = (const OskColShapeExt *)(p + off + s->ext_offset);
        const u32 *mats = (const u32 *)(p + off + x->material_offset);
        const u8 *tm = p + off + x->tri_material_offset;
        const f32 *vv = (const f32 *)(p + off + s->vert_offset);
        const u16 *ii = (const u16 *)(p + off + s->index_offset);
        for (u32 t = 0; t < s->tri_count; t++) {
            f32 x0 = vv[ii[t * 3] * 3];
            u32 want = std::floor(x0) < 600 ? 1u : 2u;
            if (mats[tm[t]] != want) bad++;
        }
        parts++;
        if (!x->next_part_offset) break;
        off += x->next_part_offset;
    }
    CHECK(parts == 2);
    CHECK(bad == 0);
    // corrupt: index out of range must be caught
    std::vector<u32> c = al;
    const OskColShape *s0 = (const OskColShape *)c.data();
    ((u16 *)((u8 *)c.data() + s0->index_offset))[0] = 65535;
    CHECK(!validate_oskh((const u8 *)c.data(), payload.size()).empty());
    CHECK(collision_key(0x1234) == osk_synth_key(OSK_ASSET_COLLISION, 0x1234, 0, 0));
}

static void test_collision_convex_door_hull() {
    // Regression: bhkConvexVerticesShape with slightly beveled door vertices (like farmhouseanimdoor01.nif in
    // Sleeping Giant Inn) and incomplete/offset planes previously dropped the front/back faces, letting the
    // player noclip straight through closed doors.
    NifBuilder nb;
    s32 root = nb.reserve("NiNode");
    W cv;
    cv.u32_(kMatWood);
    cv.f(0.05f);
    cv.zeros(24);
    const f32 verts[10][3] = {
        {-0.65f, -0.011f, 0.05f},  {0.64f, -0.011f, 0.05f},   {-0.65f, 0.010f, 0.05f},  {0.64f, 0.010f, 0.05f},
        {-0.65f, -0.010f, 2.47f},  {0.64f, -0.010f, 2.47f},   {-0.65f, 0.010f, 2.47f},  {0.64f, 0.010f, 2.47f},
        {0.00f,  -0.060f, 1.25f},  {0.00f,  0.060f, 1.25f},   // slight center bevel: only 1 vertex hits +/-Y plane
    };
    cv.u32_(10);
    for (auto &v : verts) cv.v4(v[0], v[1], v[2], 0.f);
    // Deliberately supply only 2 axis planes (mimicking rounded/partial planes in NIFs).
    cv.u32_(2);
    cv.v4(0, 1, 0, -0.06f);
    cv.v4(0, -1, 0, -0.06f);
    s32 cvb = nb.add("bhkConvexVerticesShape", cv);
    const f32 kZero[3] = {0, 0, 0}, kQId[4] = {0, 0, 0, 1};
    s32 body = add_body(nb, false, cvb, SKL_ANIMSTATIC, kMotionKeyframed, kZero, kQId);
    s32 co = add_colobj(nb, "bhkCollisionObject", root, body);
    W rn;
    nb.node(rn, "DoorRoot", kZero, 1, co, {});
    nb.set(root, rn);
    std::vector<u8> nifb = nb.finish(root);

    std::vector<u8> payload;
    ColStats st;
    std::string err;
    CHECK(convert_collision(nifb.data(), nifb.size(), ColOptions(), payload, st, err));
    CHECK(st.out_tris >= 12);
    CHECK(validate_oskh(payload.data(), payload.size()).empty());

    // Build a collision world with this door and sweep a player capsule straight through its center along +Y.
    std::vector<u32> al((payload.size() + 3) / 4);
    std::memcpy(al.data(), payload.data(), payload.size());
    OskCollisionConfig cc = {1, 4, 32};
    std::vector<u8> wmem(osk_collision_world_size(&cc));
    OskCollisionWorld *w = osk_collision_world_init(wmem.data(), wmem.size(), &cc);
    CHECK(w != nullptr);
    CHECK(osk_collision_add_instance(w, (const OskColShape *)al.data(), nullptr, 1, 42) != 0);
    OskCapsule cap = {22.f, 128.f};
    f32 feet[3] = {0.f, -60.f, 10.f}, motion[3] = {0.f, 120.f, 0.f};
    OskSweepHit hit;
    CHECK(osk_collision_sweep_capsule(w, &cap, feet, motion, 0.5f, &hit) == 1);
    CHECK(hit.owner == 42 && hit.t > 0.1f && hit.t < 0.6f);
}

// A drum of 27 sides whose points are flat and round only to Havok's rounding (ms06necromanticaltar.nif): its hull came out
// as 12,444 triangles. A hull of n points has at most 2n - 4, and every point lies in it. The same squashed flat is a floor.
static void test_collision_convex_drum() {
    for (int flat = 0; flat < 2; flat++) {
        NifBuilder nb;
        s32 root = nb.reserve("NiNode");
        W cv;
        cv.u32_(kMatWood);
        cv.f(0.05f);
        cv.zeros(24);
        const u32 sides = 27, n = 2 * sides;
        cv.u32_(n);
        u32 rnd = 12345u;
        for (u32 i = 0; i < n; i++) {
            const f32 a = 6.2831853f * (f32)(i % sides) / (f32)sides;
            f32 noise[3];
            for (auto &e : noise) rnd = rnd * 1664525u + 1013904223u, e = ((f32)(rnd >> 16) / 65536.f - 0.5f) * 2e-5f;
            cv.v4(2.2f * cosf(a) + noise[0], 2.2f * sinf(a) + noise[1], i < sides || flat ? 0.f : 0.95f + noise[2], 0.f);
        }
        cv.u32_(0);
        s32 cvb = nb.add("bhkConvexVerticesShape", cv);
        const f32 kZero[3] = {0, 0, 0}, kQId[4] = {0, 0, 0, 1};
        s32 body = add_body(nb, false, cvb, SKL_STATIC, kMotionFixed, kZero, kQId);
        s32 co = add_colobj(nb, "bhkCollisionObject", root, body);
        W rn;
        nb.node(rn, "Drum", kZero, 1, co, {});
        nb.set(root, rn);
        std::vector<u8> nifb = nb.finish(root), payload;
        ColStats st;
        std::string err;
        CHECK(convert_collision(nifb.data(), nifb.size(), ColOptions(), payload, st, err));
        CHECK(validate_oskh(payload.data(), payload.size()).empty());
        CHECK(st.out_tris <= (flat ? n - 2 : 2 * n - 4) && st.out_tris >= sides - 2);

        /* nobody falls through its top, wherever they stand on it */
        std::vector<u32> al((payload.size() + 3) / 4);
        std::memcpy(al.data(), payload.data(), payload.size());
        OskCollisionConfig cc = {1, 4, 32};
        std::vector<u8> wmem(osk_collision_world_size(&cc));
        OskCollisionWorld *w = osk_collision_world_init(wmem.data(), wmem.size(), &cc);
        CHECK(w && osk_collision_add_instance(w, (const OskColShape *)al.data(), nullptr, 1, 42) != 0);
        const f32 top = flat ? 0.f : 0.95f * 69.99125f, down[3] = {0, 0, -1};
        int missed = 0;
        for (int x = -10; x <= 10; x++)
            for (int y = -10; y <= 10; y++) {
                if (x * x + y * y > 100) continue;
                const f32 o[3] = {(f32)x * 14.5f + 0.3f, (f32)y * 14.5f + 0.2f, top + 50.f};
                OskRayHit h;
                missed += !osk_collision_raycast(w, o, down, 100.f, &h) || fabsf(h.distance - 50.f) > 0.1f;
            }
        CHECK(missed == 0);
    }
}

// Phantoms: bhkSPCollisionObject -> bhkSimpleShapePhantom (TRIGGER; its node stands at (0,0,1) havok, and the phantom's own transform says the same once more) and
// bhkSPCollisionObject -> bhkAabbPhantom (ACTORZONE); plus one solid STATIC box. Phantom triangles never reach the solid
// soup; they get their own payload with every part flagged kColxPhantom.
static void test_collision_phantoms() {
    NifBuilder nb;
    s32 root = nb.reserve("NiNode");
    auto box_shape = [&](f32 hx, f32 hy, f32 hz) {
        W w;
        w.u32_(kMatStone); w.f(0.05f); w.zeros(8); w.f(hx); w.f(hy); w.f(hz); w.f(0);
        return nb.add("bhkBoxShape", w);
    };
    // solid
    s32 solid_body = add_body(nb, false, box_shape(1, 1, 1), SKL_STATIC, kMotionFixed, kZero, kQId);
    s32 solid_co = add_colobj(nb, "bhkCollisionObject", root, solid_body);
    // simple shape phantom: shape, havok filter, world object cinfo (20 B), 8 unused, transform (4 column vec4)
    W ph;
    ph.s32_(box_shape(0.5f, 0.5f, 0.5f));
    ph.u8_(SKL_TRIGGER); ph.u8_(0); ph.u16_(0);
    ph.zeros(20 + 8);
    ph.v4(1, 0, 0, 0); ph.v4(0, 1, 0, 0); ph.v4(0, 0, 1, 0); ph.v4(0, 0, 1, 1);
    s32 ph_body = nb.add("bhkSimpleShapePhantom", ph);
    W pco;
    pco.s32_(root); pco.u16_(1); pco.s32_(ph_body);
    s32 ph_co = nb.add("bhkSPCollisionObject", pco);
    // AABB phantom: min (2,2,2) max (4,4,4) havok
    W ab;
    ab.s32_(-1);
    ab.u8_(SKL_ACTORZONE); ab.u8_(0); ab.u16_(0);
    ab.zeros(20 + 8);
    ab.v4(2, 2, 2, 0); ab.v4(4, 4, 4, 0);
    s32 ab_body = nb.add("bhkAabbPhantom", ab);
    W aco;
    aco.s32_(root); aco.u16_(1); aco.s32_(ab_body);
    s32 ab_co = nb.add("bhkSPCollisionObject", aco);
    // three child nodes carry the three collision objects
    std::vector<s32> kids;
    for (s32 co : {solid_co, ph_co, ab_co}) {
        W n;
        s32 b = nb.reserve("NiNode");
        const f32 up[3] = {0, 0, co == ph_co ? kHavokScale : 0.f};
        nb.node(n, "Part" + std::to_string(b), up, 1, co, {});
        nb.set(b, n);
        kids.push_back(b);
    }
    W rn;
    nb.node(rn, "Root", kZero, 1, -1, kids);
    nb.set(root, rn);
    std::vector<u8> nifb = nb.finish(root);

    std::vector<u8> payload, phantom;
    ColStats st;
    std::string err;
    CHECK(convert_collision_phantoms(nifb.data(), nifb.size(), ColOptions(), payload, phantom, st, err));
    CHECK(st.phantoms == 2 && st.phantom_tris == 24);
    CHECK(st.unsupported.count("bhkSPCollisionObject") == 0);
    CHECK(st.out_tris == 12);  // the solid box only
    NEAR(st.max[2], kHavokScale, 0.01);
    CHECK(!phantom.empty() && validate_oskh(phantom.data(), phantom.size()).empty());
    if (!phantom.empty()) {
        const OskColShape *s = (const OskColShape *)phantom.data();
        const OskColShapeExt *x = (const OskColShapeExt *)(phantom.data() + s->ext_offset);
        CHECK((x->flags & kColxPhantom) != 0);
        CHECK((x->layer_mask_lo & (1u << SKL_TRIGGER)) && (x->layer_mask_lo & (1u << SKL_ACTORZONE)));
        CHECK(x->total_tri_count == 24);
        NEAR(x->total_min[2], 0.5f * kHavokScale, 0.01);  // shape phantom: z in [0.5, 1.5] havok
        NEAR(x->total_max[2], 4.f * kHavokScale, 0.01);   // aabb phantom: up to 4 havok
        NEAR(x->total_min[0], -0.5f * kHavokScale, 0.01);
    }
    CHECK(phantom_collision_key(42) != collision_key(42));
    // disabled: phantoms counted as unsupported, no phantom payload, solid output unchanged
    ColOptions off;
    off.phantoms = false;
    ColStats st2;
    std::vector<u8> p2, ph2;
    CHECK(convert_collision_phantoms(nifb.data(), nifb.size(), off, p2, ph2, st2, err));
    CHECK(ph2.empty() && st2.unsupported["bhkSPCollisionObject"] == 2 && p2 == payload);
}

void run_skin_tests(int &fails);

// A dynamic body whose havok inertia tensor has products of inertia (principal moments 1, 2, 3 about axes turned
// 45 degrees about z): the moments come out as the eigenvalues and the body's inertia frame (rot) as the principal
// axes, not the tensor's diagonal in the body frame.
static void test_collision_inertia_principal() {
    NifBuilder nb;
    s32 root = nb.reserve("NiNode");
    W bx;
    bx.u32_(kMatWood); bx.f(0.05f); bx.zeros(8); bx.v4(0.5f, 0.25f, 0.125f); bx.f(0);
    s32 box = nb.add("bhkBoxShape", bx);
    const f32 c = std::sqrt(0.5f);
    const f32 R[9] = {c, -c, 0, c, c, 0, 0, 0, 1};  // row major, columns = principal axes
    const f32 m[3] = {1, 2, 3};
    f32 A[9];
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) {
            A[i * 3 + j] = 0;
            for (int k = 0; k < 3; k++) A[i * 3 + j] += R[i * 3 + k] * m[k] * R[j * 3 + k];
        }
    W w;
    w.s32_(box);
    w.u8_(SKL_CLUTTER); w.u8_(0); w.u16_(0);
    w.zeros(52 - w.b.size());
    w.v4(0, 0, 0); w.v4(0, 0, 0, 1);
    w.zeros(116 - w.b.size());
    for (int col = 0; col < 3; col++) w.v4(A[0 * 3 + col], A[1 * 3 + col], A[2 * 3 + col]);
    w.v4(0, 0, 0);  // centre
    w.f(10.f);      // mass
    w.zeros(224 - w.b.size());
    w.u8_(kMotionDynamic);
    w.zeros(250 - w.b.size());
    s32 body = nb.add("bhkRigidBody", w);
    s32 co = add_colobj(nb, "bhkCollisionObject", root, body);
    W rn;
    nb.node(rn, "Crate", kZero, 1, co, {});
    nb.set(root, rn);
    std::vector<u8> nifb = nb.finish(root);
    NifFile nif;
    NifParseOptions po;
    po.collision = true;
    std::string err;
    CHECK(nif_parse(nifb.data(), nifb.size(), po, nif, err));
    ColOptions opt;
    opt.only_dynamic = true;
    ColSoup soup;
    ColStats st;
    CHECK(extract_collision(nif, nifb.data(), nifb.size(), opt, soup, st, err));
    CHECK(soup.bodies.size() == 1);
    if (soup.bodies.empty()) return;
    const ColSoup::Body &b = soup.bodies[0];
    const f32 h2 = kHavokScale * kHavokScale;
    f32 sorted[3] = {b.inertia[0] / h2, b.inertia[1] / h2, b.inertia[2] / h2};
    std::sort(sorted, sorted + 3);
    NEAR(sorted[0], 1, 1e-4); NEAR(sorted[1], 2, 1e-4); NEAR(sorted[2], 3, 1e-4);
    for (int k = 0; k < 3; k++) {  // rot column k is a unit principal axis: A v = lambda v
        const f32 v[3] = {b.rot[k], b.rot[3 + k], b.rot[6 + k]};
        NEAR(v[0] * v[0] + v[1] * v[1] + v[2] * v[2], 1, 1e-4);
        for (int i = 0; i < 3; i++)
            NEAR(A[i * 3] * v[0] + A[i * 3 + 1] * v[1] + A[i * 3 + 2] * v[2], b.inertia[k] / h2 * v[i], 1e-4);
    }
    const f32 *r = b.rot;  // a proper rotation
    const f32 det = r[0] * (r[4] * r[8] - r[5] * r[7]) - r[1] * (r[3] * r[8] - r[5] * r[6]) + r[2] * (r[3] * r[7] - r[4] * r[6]);
    NEAR(det, 1, 1e-4);
}

static void test_collision_cms_scale() {
    // Regression: bhkCompressedMeshShape scale must be applied to extracted vertices
    NifBuilder nb;
    s32 root = nb.reserve("NiNode");
    W cd;
    cd.u32_(17); cd.u32_(18); cd.u32_(0x3ffff); cd.u32_(0x1ffff);
    cd.f(0.01f);
    cd.v4(0, 0, 0); cd.v4(2, 2, 2);
    cd.u8_(0); cd.u8_(1);
    cd.u32_(0); cd.u32_(0); cd.u32_(0);
    cd.u32_(1);
    cd.u32_(kMatStone); cd.u8_(0); cd.u8_(0); cd.u16_(0);
    cd.u32_(0);
    cd.u32_(0);
    cd.u32_(3);
    cd.v4(0, 0, 0); cd.v4(1, 0, 0); cd.v4(0, 1, 0);
    cd.u32_(1);
    cd.u16_(0); cd.u16_(1); cd.u16_(2); cd.u32_(0); cd.u16_(0);
    cd.u32_(0);  // chunks
    cd.u32_(0);  // convex piece A
    s32 cmsd = nb.add("bhkCompressedMeshShapeData", cd);
    W cms;
    cms.s32_(root); cms.u32_(0); cms.f(0.005f); cms.f(0);
    cms.v4(2.f, 3.f, 1.f);  // non-unit scale!
    cms.f(0.005f);
    cms.v4(2.f, 3.f, 1.f);
    cms.s32_(cmsd);
    s32 cmsb = nb.add("bhkCompressedMeshShape", cms);
    s32 body = add_body(nb, true, cmsb, SKL_STATIC, kMotionFixed, kZero, kQId);
    s32 col = add_colobj(nb, "bhkCollisionObject", root, body);
    W rn;
    nb.node(rn, "root", kZero, 1, col, {});
    nb.set(root, rn);
    std::vector<u8> nifb = nb.finish(root);
    NifFile nif;
    NifParseOptions po;
    po.collision = true;
    std::string err;
    CHECK(nif_parse(nifb.data(), nifb.size(), po, nif, err));
    ColOptions opt;
    ColSoup soup;
    ColStats st;
    CHECK(extract_collision(nif, nifb.data(), nifb.size(), opt, soup, st, err));
    CHECK(soup.verts.size() == 9);
    if (soup.verts.size() == 9) {
        f32 max_x = 0.f, max_y = 0.f;
        for (int i = 0; i < 3; i++) {
            max_x = std::max(max_x, soup.verts[i * 3 + 0]);
            max_y = std::max(max_y, soup.verts[i * 3 + 1]);
        }
        NEAR(max_x, 2.f * kHavokScale, 0.05f);
        NEAR(max_y, 3.f * kHavokScale, 0.05f);
    }
}

int main() {
    test_collision_phantoms();
    test_collision_inertia_principal();
    test_collision_cms_scale();
    test_collision_extract();
    test_collision_payload_runtime();
    test_collision_split_and_order();
    test_collision_convex_door_hull();
    test_collision_convex_drum();
    run_skin_tests(g_fail);
    if (g_fail) {
        std::fprintf(stderr, "%d failures\n", g_fail);
        return 1;
    }
    std::printf("oskc collision/skin tests passed\n");
    return 0;
}

// ---------------------------------------------------------------- skinned meshes
// NIF: root -> [bone nodes..., skinned NiTriShape]. Shape transform = translate(1,0,0). Bone k world =
// translate(0,0,10k). NiSkinData bone transform = inverse(BoneWorld) * ShapeWorld (so mesh-space inverse bind =
// inverse(BoneWorld)); overall transform = inverse(ShapeWorld) like vanilla data (must be ignored).
// vertex v is weighted by `w[v]` = list of (bone, weight).
static std::vector<u8> make_skin_nif(const std::vector<std::array<f32, 3>> &pos,
                                     const std::vector<std::vector<std::pair<u16, f32>>> &w,
                                     const std::vector<u16> &tris, u32 nbones) {
    NifBuilder nb;
    s32 root = nb.reserve("NiNode");
    std::vector<s32> bones;
    for (u32 k = 0; k < nbones; k++) {
        W bw;
        const f32 t[3] = {0, 0, 10.f * k};
        nb.node(bw, "Bone " + std::to_string(k) + " [B" + std::to_string(k) + "]", t, 1, -1, {});
        bones.push_back(nb.add("NiNode", bw));
    }
    u32 nv = (u32)pos.size();
    W d;
    d.s32_(0); d.u16_((u16)nv); d.u8_(0); d.u8_(0); d.u8_(1);
    for (auto &p : pos) { d.f(p[0]); d.f(p[1]); d.f(p[2]); }
    d.u16_(1); d.u32_(0); d.u8_(1);
    for (u32 i = 0; i < nv; i++) { d.f(0); d.f(0); d.f(1); }
    d.zeros(16); d.u8_(0);
    for (u32 i = 0; i < nv; i++) { d.f(0.5f); d.f(0.5f); }
    d.u16_(0); d.s32_(-1);
    d.u16_((u16)(tris.size() / 3)); d.u32_((u32)tris.size()); d.u8_(1);
    for (u16 t : tris) d.u16_(t);
    d.u16_(0);
    s32 data = nb.add("NiTriShapeData", d);
    // skin data
    W sd;
    const f32 I9[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    for (f32 v : I9) sd.f(v);
    sd.f(-1); sd.f(0); sd.f(0); sd.f(1);  // overall = translate(-1,0,0) = inverse(shape world)
    sd.u32_(nbones); sd.u8_(1);
    for (u32 k = 0; k < nbones; k++) {
        for (f32 v : I9) sd.f(v);
        sd.f(1); sd.f(0); sd.f(-10.f * k); sd.f(1);  // inverse(bone k) * shape = translate(1, 0, -10k)
        sd.zeros(16);
        std::vector<std::pair<u16, f32>> list;
        for (u32 v = 0; v < nv; v++)
            for (auto &bw : w[v]) if (bw.first == k) list.push_back({(u16)v, bw.second});
        sd.u16_((u16)list.size());
        for (auto &l : list) { sd.u16_(l.first); sd.f(l.second); }
    }
    s32 sdata = nb.add("NiSkinData", sd);
    // one partition with all bones, 4 weights per vertex, triangle list
    W sp;
    sp.u32_(1);
    sp.u16_((u16)nv); sp.u16_((u16)(tris.size() / 3)); sp.u16_((u16)nbones); sp.u16_(0); sp.u16_(4);
    for (u32 k = 0; k < nbones; k++) sp.u16_((u16)k);
    sp.u8_(1);
    for (u32 v = 0; v < nv; v++) sp.u16_((u16)v);
    sp.u8_(1);
    for (u32 v = 0; v < nv; v++)
        for (u32 j = 0; j < 4; j++) sp.f(j < w[v].size() ? w[v][j].second : 0.f);
    sp.u8_(1);
    for (u16 t : tris) sp.u16_(t);
    sp.u8_(1);
    for (u32 v = 0; v < nv; v++)
        for (u32 j = 0; j < 4; j++) sp.u8_(j < w[v].size() ? (u8)w[v][j].first : 0);
    sp.u16_(0);
    s32 spart = nb.add("NiSkinPartition", sp);
    W si;
    si.s32_(sdata); si.s32_(spart); si.s32_(root); si.u32_(nbones);
    for (s32 b : bones) si.s32_(b);
    si.u32_(1); si.u16_(0x0101); si.u16_(32);
    s32 sinst = nb.add("BSDismemberSkinInstance", si);
    W sh;
    const f32 st[3] = {1, 0, 0};
    nb.av(sh, "Body", st, 1);
    sh.s32_(data); sh.s32_(sinst); sh.u32_(0); sh.s32_(-1); sh.u8_(0); sh.s32_(-1); sh.s32_(-1);
    s32 shape = nb.add("NiTriShape", sh);
    std::vector<s32> ch = bones;
    ch.push_back(shape);
    W r;
    nb.node(r, "Root", kZero, 1, -1, ch);
    nb.set(root, r);
    return nb.finish(root);
}

static void test_skin_basic(int &fails) {
    int f0 = g_fail;
    std::vector<std::array<f32, 3>> pos = {{0, 0, 0}, {10, 0, 0}, {0, 10, 0}, {10, 10, 5}};
    std::vector<std::vector<std::pair<u16, f32>>> w = {
        {{0, 1.f}}, {{0, 0.5f}, {1, 0.5f}}, {{0, 0.25f}, {1, 0.75f}}, {{1, 1.f}}};
    std::vector<u8> nifb = make_skin_nif(pos, w, {0, 1, 2, 2, 1, 3}, 2);
    SkinResult res;
    std::string err;
    SkinOptions opt;
    CHECK(convert_skinned_nif(nifb.data(), nifb.size(), "meshes/test/body.nif", opt, res, err));
    if (!err.empty()) std::fprintf(stderr, "  skin err: %s\n", err.c_str());
    std::vector<u32> al((res.payload.size() + 3) / 4);
    std::memcpy(al.data(), res.payload.data(), res.payload.size());
    const u8 *p = (const u8 *)al.data();
    std::string v = validate_skinned_oskm(p, res.payload.size());
    if (!v.empty()) std::fprintf(stderr, "  validate: %s\n", v.c_str());
    CHECK(v.empty());
    CHECK(res.stats.bind_check_max_err < 1e-4f);  // overall transform ignored, inverse bind correct
    CHECK(res.stats.overall_not_identity == 1);
    const OskMeshHeader *h = (const OskMeshHeader *)p;
    CHECK(h->vertex_format == OSK_VF_SKINNED && h->vertex_stride == 32 && (h->flags & OSK_MESH_F_SKINNED));
    const OskSkinHeader *sh = (const OskSkinHeader *)(p + h->reserved[0]);
    CHECK(sh->magic == OSK_SKIN_MAGIC && sh->bone_count == 2 && sh->submesh_count == 1);
    const u64 *hashes = (const u64 *)(p + sh->bone_hash_offset);
    const char *n0 = "Bone 0 [B0]", *n1 = "Bone 1 [B1]";
    CHECK(hashes[0] == osk_fnv1a64(n0, std::strlen(n0), OSK_FNV64_OFFSET));
    CHECK(hashes[1] == osk_fnv1a64(n1, std::strlen(n1), OSK_FNV64_OFFSET));
    const f32 *ib = (const f32 *)(p + sh->inv_bind_offset);
    NEAR(ib[3], 0, 1e-5); NEAR(ib[7], 0, 1e-5); NEAR(ib[11], 0, 1e-5);         // bone 0 at origin
    NEAR(ib[12 + 3], 0, 1e-5); NEAR(ib[12 + 11], -10, 1e-5);                   // bone 1 at z = 10
    const OskSkinSubmesh *ss = (const OskSkinSubmesh *)(p + sh->palette_offset);
    CHECK(ss->body_part == 32 && ss->part_flags == 0x0101 && ss->palette_count == 2);
    // vertex data: positions baked with the shape transform (x + 1); weights sum to 255; 0.5/0.5 -> 128/127
    const OskSubmesh *sm = (const OskSubmesh *)(p + h->submesh_offset);
    int half = 0, quarter = 0;
    for (u32 i = 0; i < sm->vertex_count; i++) {
        const u8 *vx = p + h->vertex_offset + i * 32;
        const s16 *q = (const s16 *)vx;
        f32 x = q[0] * h->pos_scale[0] + h->pos_bias[0];
        CHECK(x > 0.5f);  // all x shifted by +1
        CHECK(vx[28] + vx[29] + vx[30] + vx[31] == 255);
        if ((vx[28] == 128 && vx[29] == 127) || (vx[28] == 127 && vx[29] == 128)) half++;
        if ((vx[28] == 191 && vx[29] == 64) || (vx[28] == 64 && vx[29] == 191)) quarter++;
    }
    CHECK(half == 1);
    CHECK(quarter == 1);
    CHECK(sh->skel_bone_offset == 0);  // no OSKS binding requested

    // v1.3 static bake: the same skinned NIF through the STATIC pipeline (osk-mesh) -> one SKIN_BAKED submesh at
    // the bind pose (shape transform baked: x + 1), triangles taken from the skin partition.
    {
        MeshOptions mo;
        mo.skip_non_render = false;  // the synthetic NIF has no shader property (ShapeClass::SkipNoShader)
        MeshResult mr;
        CHECK(convert_nif(nifb.data(), nifb.size(), "meshes/test/banner.nif", mo, mr, err));
        CHECK(validate_oskm(mr.payload.data(), mr.payload.size()).empty());
        OskMeshHeader mh;
        std::memcpy(&mh, mr.payload.data(), sizeof mh);
        OskSubmesh msm;
        std::memcpy(&msm, mr.payload.data() + mh.submesh_offset, sizeof msm);
        CHECK(mh.vertex_format != OSK_VF_SKINNED && mh.submesh_count == 1 && msm.index_count == 6);
        CHECK(msm.flags & OSK_SUBMESH_SKIN_BAKED);
        CHECK(mr.stats.skinned_baked == 1 && mr.stats.skinned_pose_max_offset < 1e-3f);
        CHECK(mh.bounds_min[0] > 0.5f && mh.bounds_max[0] < 11.5f);
        MeshOptions mo2;
        mo2.bake_skinned = false;
        MeshResult mr2;
        CHECK(!convert_nif(nifb.data(), nifb.size(), "meshes/test/banner.nif", mo2, mr2, err));
    }

    // v1.3 skeleton binding: synthetic OSKS with names {"NPC Root [Root]", "bone 1 [b1]", "Other"} -> mesh bone 0
    // ("Bone 0 [B0]") unresolved, mesh bone 1 resolves case-insensitively to skeleton bone 1.
    {
        const char *names[3] = {"NPC Root [Root]", "bone 1 [b1]", "Other"};
        std::vector<u8> os(512, 0);
        OskSkelHeader kh{};
        kh.magic = OSK_SKEL_MAGIC; kh.version = OSK_SKEL_VERSION; kh.bone_count = 3; kh.bone_stride = 4;
        kh.flags = OSK_SKEL_F_HAS_NAMES; kh.com_bone = OSK_ANIM_NO_BONE;
        kh.name_hash_offset = 64; kh.lookup_offset = 80; kh.names_offset = 112;
        std::vector<OskSkelNameLookup> lk(3);
        u32 noff = 12;
        for (u16 i = 0; i < 3; i++) {
            u32 hh = osk_anim_name_hash(names[i]);
            std::memcpy(os.data() + 64 + i * 4, &hh, 4);
            lk[i] = {hh, i, 0};
            std::memcpy(os.data() + 112 + i * 4, &noff, 4);
            std::memcpy(os.data() + 112 + noff, names[i], std::strlen(names[i]) + 1);
            noff += (u32)std::strlen(names[i]) + 1;
        }
        std::sort(lk.begin(), lk.end(), [](const OskSkelNameLookup &x, const OskSkelNameLookup &y) { return x.hash < y.hash; });
        std::memcpy(os.data() + 80, lk.data(), sizeof(OskSkelNameLookup) * 3);
        kh.total_size = (u32)os.size();
        std::memcpy(os.data(), &kh, sizeof kh);
        SkelBinding sb;
        std::string pe;
        u64 skey = osk_path_key("meshes/test/skeleton.hkx");
        CHECK(parse_osks(os.data(), os.size(), skey, sb, pe));
        CHECK(resolve_skel_bone(sb, "NPC ROOT [ROOT]") == 0);
        CHECK(resolve_skel_bone(sb, "missing") == OSK_ANIM_NO_BONE);
        SkinOptions ob;
        ob.skel_binding = &sb;
        SkinResult rb;
        CHECK(convert_skinned_nif(nifb.data(), nifb.size(), "meshes/test/body.nif", ob, rb, err));
        std::vector<u32> alb((rb.payload.size() + 3) / 4);
        std::memcpy(alb.data(), rb.payload.data(), rb.payload.size());
        const u8 *pb = (const u8 *)alb.data();
        CHECK(validate_skinned_oskm(pb, rb.payload.size()).empty());
        const OskMeshHeader *hb = (const OskMeshHeader *)pb;
        const OskSkinHeader *shb = (const OskSkinHeader *)(pb + hb->reserved[0]);
        CHECK(shb->skel_bone_offset != 0 && (shb->skel_bone_offset & 15) == 0);
        CHECK(((u64)shb->skeleton_key_hi << 32 | shb->skeleton_key_lo) == skey);
        const u16 *skb = (const u16 *)(pb + shb->skel_bone_offset);
        CHECK(skb[0] == OSK_ANIM_NO_BONE && skb[1] == 1);
        CHECK(rb.stats.osks_resolved == 1 && rb.stats.osks_unresolved == 1);
    }

    // palette split: 6 bones, each vertex bound to its own bone, 2 triangles, palette limit 4 -> 2 submeshes
    std::vector<std::array<f32, 3>> p6 = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {5, 0, 0}, {6, 0, 0}, {5, 1, 0}};
    std::vector<std::vector<std::pair<u16, f32>>> w6;
    for (u16 k = 0; k < 6; k++) w6.push_back({{k, 1.f}});
    std::vector<u8> n6 = make_skin_nif(p6, w6, {0, 1, 2, 3, 4, 5}, 6);
    SkinResult r6;
    SkinOptions o6;
    o6.max_palette = 4;
    CHECK(convert_skinned_nif(n6.data(), n6.size(), "meshes/test/split.nif", o6, r6, err));
    CHECK(r6.stats.submeshes == 2 && r6.stats.partitions_split == 1 && r6.stats.max_palette == 3);
    std::vector<u32> a6((r6.payload.size() + 3) / 4);
    std::memcpy(a6.data(), r6.payload.data(), r6.payload.size());
    CHECK(validate_skinned_oskm((const u8 *)a6.data(), r6.payload.size()).empty());
    CHECK(r6.stats.bind_check_max_err < 1e-4f);
    fails += 0;
    (void)f0;
}

// T-CHARS: geometry without NIF normals (model-space-normal heads/bodies) gets smooth area-weighted normals, welded
// across vertices that share a position (UV seams), instead of the old constant (0, 0, 1).
static void test_smooth_normals(int &fails) {
    (void)fails;
    // a unit "roof": two quads meeting at the ridge x = 0 at 45 degrees; the ridge vertices are duplicated (UV seam)
    const std::vector<f32> pos = {
        -1, 0, 0,  0, 0, 1,  0, 1, 1,  -1, 1, 0,   // left slope, normal (-1, 0, 1)/sqrt2
        0, 0, 1,  1, 0, 0,  1, 1, 0,  0, 1, 1,     // right slope (ridge vertices 4, 7 duplicate 1, 2)
    };
    const std::vector<u32> tris = {0, 1, 3, 1, 2, 3, 4, 5, 6, 4, 6, 7};  // each ridge position: 2+2 or 1+1 faces
    std::vector<f32> n = smooth_normals(pos, tris);
    CHECK(n.size() == pos.size());
    const f32 s = 0.70710678f;
    // outer edges keep their face normal (cross(e0, e1) orientation of the CCW triangles)
    NEAR(std::fabs(n[0 * 3 + 0]), s, 1e-4);
    NEAR(std::fabs(n[0 * 3 + 2]), s, 1e-4);
    // the ridge (both copies) is the average: straight up / down along z, identical across the seam
    for (int v : {1, 2, 4, 7}) {
        NEAR(n[v * 3 + 0], 0.0, 1e-4);
        NEAR(n[v * 3 + 1], 0.0, 1e-4);
        NEAR(std::fabs(n[v * 3 + 2]), 1.0, 1e-4);
    }
    NEAR(n[1 * 3 + 2], n[4 * 3 + 2], 1e-6);
    // orientation consistent with the face winding: left slope normal z and ridge z share a sign
    CHECK((n[0 * 3 + 2] > 0) == (n[1 * 3 + 2] > 0));
    // unused vertex -> fallback (0, 0, 1)
    std::vector<f32> n2 = smooth_normals({0, 0, 0, 1, 0, 0, 0, 1, 0, 5, 5, 5}, {0, 1, 2});
    NEAR(n2[3 * 3 + 2], 1.0, 1e-6);
    NEAR(std::fabs(n2[0 * 3 + 2]), 1.0, 1e-6);
}

void run_skin_tests(int &fails) {
    test_skin_basic(fails);
    test_smooth_normals(fails);
}
