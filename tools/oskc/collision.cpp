#include "collision.h"

#include "util.h"

#include <osk/collision.h>

extern "C" {
#include "game/collision.h"
}

#include <osk/hash.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unordered_map>

// The OSKH payload embeds engine/game's OskColShape verbatim: make sure its layout has no pointer- or
// ABI-dependent parts (it must be identical on the 64-bit host and the 32-bit ARM Vita).
static_assert(sizeof(OskColShape) == 56, "OskColShape layout changed");
static_assert(offsetof(OskColShape, node_offset) == 40 && offsetof(OskColShape, ext_offset) == 52, "OskColShape layout");
static_assert(sizeof(OskColNode) == 32, "OskColNode layout changed");
static_assert(alignof(OskColShape) == 4 && alignof(OskColNode) == 4, "OskColShape alignment");

namespace oska {

const char *skyrim_layer_name(u32 l) {
    static const char *n[] = {"UNIDENTIFIED", "STATIC", "ANIMSTATIC", "TRANSPARENT", "CLUTTER", "WEAPON",
                              "PROJECTILE", "SPELL", "BIPED", "TREES", "PROPS", "WATER", "TRIGGER", "TERRAIN",
                              "TRAP", "NONCOLLIDABLE", "CLOUD_TRAP", "GROUND", "PORTAL", "DEBRIS_SMALL",
                              "DEBRIS_LARGE", "ACOUSTIC_SPACE", "ACTORZONE", "PROJECTILEZONE", "GASTRAP",
                              "SHELLCASING", "TRANSPARENT_SMALL", "INVISIBLE_WALL", "TRANSPARENT_SMALL_ANIM",
                              "WARD", "CHARCONTROLLER", "STAIRHELPER", "DEADBIP", "BIPED_NO_CC", "AVOIDBOX",
                              "COLLISIONBOX", "CAMERASPHERE", "DOORDETECTION", "CONEPROJECTILE", "CAMERAPICK",
                              "ITEMPICK", "LINEOFSIGHT", "PATHPICK", "CUSTOMPICK1", "CUSTOMPICK2",
                              "SPELLEXPLOSION", "DROPPINGPICK"};
    return l < SKL_COUNT ? n[l] : "?";
}

u64 default_solid_layers() {
    const u32 l[] = {SKL_UNIDENTIFIED, SKL_CLUTTER, SKL_STATIC, SKL_ANIMSTATIC, SKL_TRANSPARENT, SKL_TREES, SKL_PROPS, SKL_TERRAIN, SKL_TRAP,
                     SKL_GROUND, SKL_DEBRIS_LARGE, SKL_INVISIBLE_WALL, SKL_STAIRHELPER};
    u64 m = 0;
    for (u32 v : l) m |= 1ull << v;
    return m;
}

u64 collision_key(u64 mesh_key) { return osk_collision_key(mesh_key); }
u64 phantom_collision_key(u64 mesh_key) { return osk_synth_key(OSK_ASSET_COLLISION, (u32)mesh_key, (u32)(mesh_key >> 32), 1); }

namespace {

// Row-major 3x4, column vectors.
struct M34 {
    f32 m[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    static M34 mul(const M34 &a, const M34 &b) {
        M34 r;
        for (int i = 0; i < 3; i++) {
            for (int j = 0; j < 3; j++)
                r.m[i * 4 + j] = a.m[i * 4] * b.m[j] + a.m[i * 4 + 1] * b.m[4 + j] + a.m[i * 4 + 2] * b.m[8 + j];
            r.m[i * 4 + 3] = a.m[i * 4] * b.m[3] + a.m[i * 4 + 1] * b.m[7] + a.m[i * 4 + 2] * b.m[11] + a.m[i * 4 + 3];
        }
        return r;
    }
    static M34 scale(f32 s) {
        M34 r;
        r.m[0] = r.m[5] = r.m[10] = s;
        return r;
    }
    static M34 quat_trans(const f32 q[4], const f32 t[3]) {  // q = x y z w
        f32 x = q[0], y = q[1], z = q[2], w = q[3];
        f32 n = std::sqrt(x * x + y * y + z * z + w * w);
        if (n < 1e-12f) { x = y = z = 0; w = 1; } else { x /= n; y /= n; z /= n; w /= n; }
        M34 r;
        r.m[0] = 1 - 2 * (y * y + z * z); r.m[1] = 2 * (x * y - z * w);     r.m[2] = 2 * (x * z + y * w);
        r.m[4] = 2 * (x * y + z * w);     r.m[5] = 1 - 2 * (x * x + z * z); r.m[6] = 2 * (y * z - x * w);
        r.m[8] = 2 * (x * z - y * w);     r.m[9] = 2 * (y * z + x * w);     r.m[10] = 1 - 2 * (x * x + y * y);
        r.m[3] = t[0]; r.m[7] = t[1]; r.m[11] = t[2];
        return r;
    }
    void point(const f32 *p, f32 *o) const {
        f32 x = p[0], y = p[1], z = p[2];
        for (int i = 0; i < 3; i++) o[i] = m[i * 4] * x + m[i * 4 + 1] * y + m[i * 4 + 2] * z + m[i * 4 + 3];
    }
};

struct Vec3 {
    f32 x, y, z;
};
// Symmetric 3x3 eigen-decomposition by cyclic Jacobi rotations: A (row major) = V diag(e) V^T, V's columns the
// principal axes (a proper rotation: a product of plane rotations). A diagonal A keeps V = identity and its order.
static void jacobi3(const f32 a_in[9], f32 e[3], f32 v_out[9]) {
    double a[3][3], v[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 3; j++) a[i][j] = 0.5 * ((double)a_in[i * 3 + j] + (double)a_in[j * 3 + i]);
    for (int sweep = 0; sweep < 32; sweep++) {
        const double off = a[0][1] * a[0][1] + a[0][2] * a[0][2] + a[1][2] * a[1][2];
        const double diag = a[0][0] * a[0][0] + a[1][1] * a[1][1] + a[2][2] * a[2][2];
        if (off <= 1e-24 * diag || off == 0.0) break;
        for (int p = 0; p < 2; p++)
            for (int q = p + 1; q < 3; q++) {
                if (a[p][q] == 0.0) continue;
                const double th = (a[q][q] - a[p][p]) / (2.0 * a[p][q]);
                const double t = (th >= 0 ? 1.0 : -1.0) / (std::fabs(th) + std::sqrt(th * th + 1.0));
                const double c = 1.0 / std::sqrt(t * t + 1.0), sn = t * c;
                for (int k = 0; k < 3; k++) {  // A <- A J
                    const double kp = a[k][p], kq = a[k][q];
                    a[k][p] = c * kp - sn * kq, a[k][q] = sn * kp + c * kq;
                }
                for (int k = 0; k < 3; k++) {  // A <- J^T A
                    const double pk = a[p][k], qk = a[q][k];
                    a[p][k] = c * pk - sn * qk, a[q][k] = sn * pk + c * qk;
                }
                for (int k = 0; k < 3; k++) {  // V <- V J
                    const double kp = v[k][p], kq = v[k][q];
                    v[k][p] = c * kp - sn * kq, v[k][q] = sn * kp + c * kq;
                }
            }
    }
    for (int i = 0; i < 3; i++) {
        e[i] = (f32)a[i][i];
        for (int j = 0; j < 3; j++) v_out[i * 3 + j] = (f32)v[i][j];
    }
}

static Vec3 v3(f32 x, f32 y, f32 z) { return {x, y, z}; }
static Vec3 sub(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static Vec3 add(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
static Vec3 mulv(Vec3 a, f32 s) { return {a.x * s, a.y * s, a.z * s}; }
static Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
static f32 dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static f32 len(Vec3 a) { return std::sqrt(dot(a, a)); }
static Vec3 norm(Vec3 a) {
    f32 l = len(a);
    return l > 1e-20f ? mulv(a, 1.f / l) : a;
}

class Extractor {
public:
    Extractor(const NifFile &nif, const u8 *d, size_t n, const ColOptions &o, ColSoup &out, ColStats &st)
        : nif_(nif), bt_(nif.blocks), d_(d), opt_(o), out_(out), st_(st) { (void)n; }

    void run() {
        for (const NifCollisionRef &c : nif_.collisions) {
            if (c.hidden) st_.hidden_objects++;
            if (c.hidden && !opt_.include_hidden) continue;
            M34 owner;
            std::memcpy(owner.m, c.world, sizeof owner.m);
            size_t t0 = out_.material.size(), s0 = st_.src_tris;
            desc_.clear();
            object(c.block, owner);
            f32 mn[3] = {1e30f, 1e30f, 1e30f}, mx[3] = {-1e30f, -1e30f, -1e30f};
            for (size_t i = t0 * 9; i < out_.verts.size(); i += 3)
                for (int k = 0; k < 3; k++) {
                    mn[k] = std::min(mn[k], out_.verts[i + k]);
                    mx[k] = std::max(mx[k], out_.verts[i + k]);
                }
            st_.object_desc.push_back(fmt("owner '%s'%s %s: src %zu kept %zu min [%.0f %.0f %.0f] max [%.0f %.0f %.0f]",
                                          c.owner_name.c_str(), c.hidden ? " (hidden)" : "", desc_.c_str(),
                                          (size_t)(st_.src_tris - s0), out_.material.size() - t0, mn[0], mn[1], mn[2],
                                          mx[0], mx[1], mx[2]));
        }
    }

private:
    const NifFile &nif_;
    const NifBlockTable &bt_;
    const u8 *d_;
    const ColOptions &opt_;
    ColSoup &out_;
    ColStats &st_;
    std::string desc_;
    u8 motion_ = 0;
    u32 part_ = 0; // which convex piece (box, sphere, hull, mesh) the triangles come from
    f32 skin_ = 0;  // see ColSoup::Body::skin
    u8 layer_ = 0;  // layer of the body being emitted (overridden per sub-part for CMS/packed data)
    bool phantom_ = false;  // emitting a phantom shape (ColSoup::phantom_*)

    Reader block(s32 b) const { return Reader(d_ + bt_.offs[(size_t)b], bt_.sizes[(size_t)b]); }
    const std::string &type(s32 b) const { return bt_.type(b); }
    bool valid(s32 b) const { return bt_.valid(b); }
    void unsupported(const std::string &t) { st_.unsupported[t]++; }
    void check_consumed(const Reader &r, s32 b) {
        if (r.pos() != r.size()) {
            st_.size_mismatch++;
            if (st_.size_mismatch_types.size() < 16)
                st_.size_mismatch_types.push_back(type(b) + fmt("(%zu/%zu)", r.pos(), r.size()));
        }
    }

    void object(s32 b, const M34 &owner) {
        if (!valid(b)) return;
        const std::string &t = type(b);
        st_.objects++;
        if (t == "bhkSPCollisionObject" || t == "bhkPCollisionObject") {
            st_.phantoms++;  // phantoms (triggers, acoustic / actor zones): never solid, own soup
            if (!opt_.phantoms) { unsupported(t); return; }
            phantom(b, owner);
            return;
        }
        if (t != "bhkCollisionObject" && t != "bhkBlendCollisionObject") {
            unsupported(t);
            return;
        }
        if (t == "bhkBlendCollisionObject") st_.blend_objects++;
        Reader r = block(b);
        r.s32_();  // target
        u16 obj_flags = r.u16_();  // flags (bit 0 = ACTIVE)
        s32 body = r.s32_();
        if (t == "bhkBlendCollisionObject") { r.f32_(); r.f32_(); }  // heir gain, vel gain
        check_consumed(r, b);
        if (opt_.only_dynamic && !(obj_flags & 0x0001u)) return;
        if (!valid(body)) return;
        const std::string &bty = type(body);
        if (bty != "bhkRigidBody" && bty != "bhkRigidBodyT") {
            unsupported(bty);
            if (bty.find("Phantom") != std::string::npos) st_.phantoms++;
            return;
        }
        st_.bodies++;
        Reader br = block(body);
        s32 shape = br.s32_();
        u8 layer = br.u8_();
        // bhkRigidBodyCInfo2010 (bsver 83): translation Vec4 @52, rotation quat xyzw @68, motion type @224
        M34 body_xf;
        ColSoup::Body pb;
        f32 inertia_axes[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};  // principal axes in the body frame (columns)
        if (br.size() >= 232) {
            br.seek(52);
            f32 tr[4], q[4];
            for (f32 &v : tr) v = br.f32_();
            for (f32 &v : q) v = br.f32_();
            // bhkRigidBodyCInfo2010 continued: lin vel @84, ang vel @100, inertia hkMatrix3 @116 (3 x Vec4),
            // center Vec4 @164, mass @180, lin damp @184, ang damp @188, time factor @192, gravity factor @196,
            // friction @200, rolling friction @204, restitution @208, max lin/ang vel @212/216, penetration
            // depth @220, motion system @224, deactivator @225, solver deactivation @226, quality @227
            br.seek(116);
            f32 I[12];
            for (f32 &v : I) v = br.f32_();
            f32 cen[4];
            for (f32 &v : cen) v = br.f32_();
            pb.mass = br.f32_();
            pb.lin_damp = br.f32_();
            pb.ang_damp = br.f32_();
            br.f32_(), br.f32_();
            pb.friction = br.f32_();
            br.f32_();
            pb.restitution = br.f32_();
            // hkMatrix3 = three column Vec4s; a tensor with products of inertia is diagonalised, its principal
            // axes folded into the body's inertia frame (pb.rot below)
            const f32 h2 = kHavokScale * kHavokScale;
            f32 A[9];
            for (int r = 0; r < 3; r++)
                for (int c = 0; c < 3; c++) A[r * 3 + c] = I[c * 4 + r];
            f32 e[3];
            jacobi3(A, e, inertia_axes);
            for (int k = 0; k < 3; k++) pb.inertia[k] = e[k] * h2;
            pb.com[0] = cen[0], pb.com[1] = cen[1], pb.com[2] = cen[2]; // body space, havok units (placed below)
            br.seek(224);
            motion_ = br.u8_();
            br.u8_(), br.u8_();
            pb.quality = br.u8_();
            st_.motion_types[motion_]++;
            if (bty == "bhkRigidBodyT") body_xf = M34::quat_trans(q, tr);
        } else {
            st_.warnings.push_back(fmt("%s block %d too small (%zu)", bty.c_str(), body, br.size()));
        }
        layer_ = layer;
        desc_ += fmt("%s layer %u(%s)", bty.c_str(), layer, skyrim_layer_name(layer));
        // object space = owner * havok_scale * body (* shape-local transforms)
        M34 m = M34::mul(owner, M34::mul(M34::scale(kHavokScale), body_xf));
        // TESV.exe 0x00d34930 (isDynamicMotion: 1, 2, 3, 6) + 0x00d1a1c9 (mass > 0)
        const bool dyn = is_dynamic_motion(motion_) && (!opt_.only_dynamic || pb.mass > 0.f);
        const u32 first = (u32)out_.material.size();
        skin_ = 0;
        shape_(shape, m, 0);
        if (opt_.only_dynamic && dyn) {
            pb.skin = skin_;
            pb.tri_first = first;
            pb.tri_count = (u32)out_.material.size() - first;
            pb.layer = layer, pb.motion = motion_;
            if (pb.tri_count) pb.material = out_.material[first];
            f32 c[3] = {pb.com[0], pb.com[1], pb.com[2]};
            m.point(c, pb.com);
            // rotation part of owner * body (unit scale): columns of m / its scale
            const f32 sc = std::sqrt(m.m[0] * m.m[0] + m.m[4] * m.m[4] + m.m[8] * m.m[8]);
            f32 br[9];
            for (int i = 0; i < 3; i++)
                for (int j = 0; j < 3; j++) br[i * 3 + j] = sc > 0 ? m.m[i * 4 + j] / sc : (i == j);
            for (int i = 0; i < 3; i++)  // inertia frame -> object space = body rotation * principal axes
                for (int j = 0; j < 3; j++)
                    pb.rot[i * 3 + j] = br[i * 3] * inertia_axes[j] + br[i * 3 + 1] * inertia_axes[3 + j] + br[i * 3 + 2] * inertia_axes[6 + j];
            const f32 os = sc / kHavokScale; // the owner's own scale grows the inertia with its size
            for (f32 &v : pb.inertia) v *= os * os;
            if (pb.tri_count) out_.bodies.push_back(pb);
        }
    }

    // bhkSPCollisionObject / bhkPCollisionObject {target, u16 flags, body} -> bhkSimpleShapePhantom {shape, havok
    // filter (layer @4), world object cinfo, 8 unused bytes, hkTransform as 4 column Vec4 (last 64 bytes)} or
    // bhkAabbPhantom {..., 8 unused bytes, hkAabb min / max Vec4 (last 32 bytes)}. Havok units.
    void phantom(s32 b, const M34 &owner) {
        Reader r = block(b);
        r.s32_();  // target
        r.u16_();  // flags
        s32 body = r.s32_();
        if (!valid(body)) return;
        const std::string &bty = type(body);
        Reader br = block(body);
        const u8 saved_motion = motion_;
        motion_ = kMotionFixed;
        phantom_ = true;
        if (bty == "bhkSimpleShapePhantom" && br.size() >= 8 + 64) {
            s32 shape = br.s32_();
            layer_ = br.u8_();
            br.seek(br.size() - 64);
            f32 f[16];
            for (f32 &v : f) v = br.f32_();
            M34 xf;  // columns: x axis, y axis, z axis, translation
            for (int i = 0; i < 3; i++) {
                for (int j = 0; j < 3; j++) xf.m[i * 4 + j] = f[j * 4 + i];
                xf.m[i * 4 + 3] = f[12 + i];
            }
            desc_ += fmt("%s layer %u(%s) ", bty.c_str(), layer_, skyrim_layer_name(layer_));
            shape_(shape, M34::mul(owner, M34::mul(M34::scale(kHavokScale), xf)), 0);
        } else if (bty == "bhkAabbPhantom" && br.size() >= 8 + 32) {
            br.s32_();
            layer_ = br.u8_();
            br.seek(br.size() - 32);
            f32 mn[4], mx[4];
            for (f32 &v : mn) v = br.f32_();
            for (f32 &v : mx) v = br.f32_();
            const f32 q_id[4] = {0, 0, 0, 1};
            const f32 centre[3] = {(mn[0] + mx[0]) * 0.5f, (mn[1] + mx[1]) * 0.5f, (mn[2] + mx[2]) * 0.5f};
            M34 t = M34::quat_trans(q_id, centre);
            desc_ += fmt("%s layer %u(%s) ", bty.c_str(), layer_, skyrim_layer_name(layer_));
            box(v3((mx[0] - mn[0]) * 0.5f, (mx[1] - mn[1]) * 0.5f, (mx[2] - mn[2]) * 0.5f),
                M34::mul(owner, M34::mul(M34::scale(kHavokScale), t)), 0);
        } else {
            unsupported(bty);
        }
        phantom_ = false;
        motion_ = saved_motion;
    }

    void emit(const Vec3 &a, const Vec3 &b, const Vec3 &c, const M34 &m, u32 mat, u8 layer) {
        if (phantom_) {
            f32 p[3][3] = {{a.x, a.y, a.z}, {b.x, b.y, b.z}, {c.x, c.y, c.z}};
            for (auto &v : p) {
                f32 o[3];
                m.point(v, o);
                out_.phantom_verts.insert(out_.phantom_verts.end(), {o[0], o[1], o[2]});
            }
            out_.phantom_layer.push_back(layer);
            st_.phantom_tris++;
            (void)mat;
            return;
        }
        st_.src_tris++;
        st_.layer_motion_tris[(u32)layer << 8 | motion_]++;
        bool dynamic = is_dynamic_motion(motion_);
        if (opt_.only_dynamic ? !dynamic
                              : (layer >= 64 || !(opt_.solid_layers & (1ull << layer)) || (dynamic && !opt_.keep_dynamic))) {
            st_.layer_tris_dropped[layer]++;
            return;
        }
        st_.layer_tris_kept[layer]++;
        f32 p[3][3] = {{a.x, a.y, a.z}, {b.x, b.y, b.z}, {c.x, c.y, c.z}};
        for (auto &v : p) {
            f32 o[3];
            m.point(v, o);
            out_.verts.insert(out_.verts.end(), {o[0], o[1], o[2]});
        }
        out_.material.push_back(mat);
        out_.layer.push_back(layer);
        out_.part.push_back(part_);
    }

    void box(const Vec3 &h, const M34 &m, u32 mat) {
        part_++;
        Vec3 c[8];
        for (int i = 0; i < 8; i++) c[i] = v3(i & 1 ? h.x : -h.x, i & 2 ? h.y : -h.y, i & 4 ? h.z : -h.z);
        // faces CCW seen from outside
        static const int f[6][4] = {{0, 2, 3, 1}, {4, 5, 7, 6}, {0, 1, 5, 4}, {2, 6, 7, 3}, {0, 4, 6, 2}, {1, 3, 7, 5}};
        for (auto &q : f) {
            emit(c[q[0]], c[q[1]], c[q[2]], m, mat, layer_);
            emit(c[q[0]], c[q[2]], c[q[3]], m, mat, layer_);
        }
    }

    // Capsule (r > 0) between p0 and p1 (sphere when p0 == p1): latitude/longitude tessellation.
    void capsule(Vec3 p0, Vec3 p1, f32 r, const M34 &m, u32 mat) {
        part_++;
        int seg = std::max(4, opt_.round_segments);
        int rings = std::max(2, seg / 4);  // per hemisphere
        Vec3 axis = sub(p1, p0);
        f32 L = len(axis);
        Vec3 a = L > 1e-6f ? mulv(axis, 1.f / L) : v3(0, 0, 1);
        Vec3 u = norm(cross(a, std::fabs(a.z) < 0.9f ? v3(0, 0, 1) : v3(1, 0, 0)));
        Vec3 v = cross(a, u);
        // rows from the p0 pole (-a) to the p1 pole (+a)
        std::vector<std::vector<Vec3>> rowsv;
        auto ring = [&](Vec3 c, f32 rr, f32 h) {
            std::vector<Vec3> rw;
            for (int i = 0; i < seg; i++) {
                f32 t = 6.2831853f * i / seg;
                rw.push_back(add(add(c, mulv(a, h)), add(mulv(u, rr * std::cos(t)), mulv(v, rr * std::sin(t)))));
            }
            rowsv.push_back(rw);
        };
        for (int k = 1; k <= rings; k++) {  // lower hemisphere (around p0)
            f32 phi = 1.5707963f * (1.f - (f32)k / rings);
            ring(p0, r * std::cos(phi), -r * std::sin(phi));
        }
        for (int k = 0; k < rings; k++) {  // upper hemisphere (around p1)
            f32 phi = 1.5707963f * ((f32)k / rings);
            if (k == 0 && L <= 1e-6f) continue;  // sphere: equator already emitted
            ring(p1, r * std::cos(phi), r * std::sin(phi));
        }
        Vec3 bot = sub(p0, mulv(a, r)), top = add(p1, mulv(a, r));
        auto &first = rowsv.front();
        for (int i = 0; i < seg; i++) emit(bot, first[(i + 1) % seg], first[i], m, mat, layer_);
        for (size_t k = 0; k + 1 < rowsv.size(); k++) {
            auto &r0 = rowsv[k], &r1 = rowsv[k + 1];
            for (int i = 0; i < seg; i++) {
                int j = (i + 1) % seg;
                emit(r0[i], r0[j], r1[j], m, mat, layer_);
                emit(r0[i], r1[j], r1[i], m, mat, layer_);
            }
        }
        auto &last = rowsv.back();
        for (int i = 0; i < seg; i++) emit(top, last[i], last[(i + 1) % seg], m, mat, layer_);
    }

    // Convex hull from vertices: compute the watertight 3D convex hull directly from `vs` (Havok's stored
    // planes in bhkConvexVerticesShape are offset/rounded and often have <3 vertices within a plane epsilon,
    // which previously dropped main faces on thin shapes like farmhouseanimdoor01/02). Falls back to 2D hull
    // when all vertices are coplanar.
    void convex(const std::vector<Vec3> &vs, const std::vector<std::array<f32, 4>> &planes, const M34 &m, u32 mat) {
        part_++;
        (void)planes;
        if (vs.size() < 3) return;
        struct D3 {
            double x, y, z;
        };
        auto dsub = [](D3 a, D3 b) -> D3 { return {a.x - b.x, a.y - b.y, a.z - b.z}; };
        auto dcross = [](D3 a, D3 b) -> D3 {
            return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
        };
        auto ddot = [](D3 a, D3 b) -> double { return a.x * b.x + a.y * b.y + a.z * b.z; };
        auto dlen2 = [&](D3 a) -> double { return ddot(a, a); };

        double ext = 0.0;
        for (const auto &p : vs)
            ext = std::max({ext, (double)std::fabs(p.x), (double)std::fabs(p.y), (double)std::fabs(p.z)});
        const double scale = std::max(1.0, ext);
        const double dup2 = (1e-5 * scale) * (1e-5 * scale);
        std::vector<D3> pts;
        pts.reserve(vs.size());
        for (const auto &p : vs) {
            D3 q{p.x, p.y, p.z};
            bool dup = false;
            for (const auto &e : pts)
                if (dlen2(dsub(q, e)) <= dup2) { dup = true; break; }
            if (!dup) pts.push_back(q);
        }
        const int n = (int)pts.size();
        if (n < 3) return;

        // Pick initial non-collinear triangle (i0, i1, i2) maximizing span and area.
        int i0 = 0;
        for (int i = 1; i < n; i++)
            if (pts[i].x < pts[i0].x) i0 = i;
        int i1 = -1;
        double best = 0.0;
        for (int i = 0; i < n; i++) {
            double d2 = dlen2(dsub(pts[i], pts[i0]));
            if (d2 > best) { best = d2; i1 = i; }
        }
        if (i1 < 0 || best <= dup2) return;
        D3 e01 = dsub(pts[i1], pts[i0]);
        int i2 = -1;
        best = 0.0;
        for (int i = 0; i < n; i++) {
            if (i == i0 || i == i1) continue;
            double a2 = dlen2(dcross(e01, dsub(pts[i], pts[i0])));
            if (a2 > best) { best = a2; i2 = i; }
        }
        if (i2 < 0 || best <= 1e-12 * scale * scale * scale * scale) return;

        D3 n0 = dcross(e01, dsub(pts[i2], pts[i0]));
        double n0len = std::sqrt(dlen2(n0));
        n0 = {n0.x / n0len, n0.y / n0len, n0.z / n0len};

        int i3 = -1;
        best = 0.0;
        for (int i = 0; i < n; i++) {
            if (i == i0 || i == i1 || i == i2) continue;
            double h = std::fabs(ddot(dsub(pts[i], pts[i0]), n0));
            if (h > best) { best = h; i3 = i; }
        }

        auto emit_d = [&](int a, int b, int c) {
            emit(v3((f32)pts[a].x, (f32)pts[a].y, (f32)pts[a].z),
                 v3((f32)pts[b].x, (f32)pts[b].y, (f32)pts[b].z),
                 v3((f32)pts[c].x, (f32)pts[c].y, (f32)pts[c].z), m, mat, layer_);
        };

        // Coplanar fallback: 2D convex hull in the plane of (i0, i1, i2).
        const double span = std::sqrt(dlen2(e01));
        if (i3 < 0 || best <= 5e-4 * span) {
            double e01len = std::sqrt(dlen2(e01));
            D3 u = {e01.x / e01len, e01.y / e01len, e01.z / e01len};
            D3 w = dcross(n0, u);
            struct P2 { double x, y; int idx; };
            std::vector<P2> p2(n);
            for (int i = 0; i < n; i++) {
                D3 d = dsub(pts[i], pts[i0]);
                p2[i] = {ddot(d, u), ddot(d, w), i};
            }
            std::sort(p2.begin(), p2.end(), [](const P2 &a, const P2 &b) {
                return a.x != b.x ? a.x < b.x : a.y < b.y;
            });
            auto cross2d = [](const P2 &o, const P2 &a, const P2 &b) {
                return (a.x - o.x) * (b.y - o.y) - (a.y - o.y) * (b.x - o.x);
            };
            std::vector<P2> hull;
            for (const auto &p : p2) {
                while (hull.size() >= 2 && cross2d(hull[hull.size() - 2], hull.back(), p) <= 0.0) hull.pop_back();
                hull.push_back(p);
            }
            size_t lower = hull.size();
            for (int i = n - 2; i >= 0; i--) {
                while (hull.size() > lower && cross2d(hull[hull.size() - 2], hull.back(), p2[i]) <= 0.0) hull.pop_back();
                hull.push_back(p2[i]);
            }
            if (hull.size() > 1) hull.pop_back();
            for (size_t i = 1; i + 1 < hull.size(); i++) emit_d(hull[0].idx, hull[i].idx, hull[i + 1].idx);
            return;
        }

        // The sides of Havok's hulls are flat to its rounding only, and slivers between nearly coplanar points have any
        // normal: each point then saw faces it should not, and an altar of 54 points came out as 12,444 triangles. So the
        // faces are found on points moved by up to 1e-4 of the size (a hundredth of a unit on a table), where no four lie
        // in one plane and there are at most 2n - 4 of them, and emitted on the points as they are.
        const std::vector<D3> exact = pts;
        u32 rnd = 0x9E3779B9u;
        auto jitter = [&]() {
            rnd ^= rnd << 13, rnd ^= rnd >> 17, rnd ^= rnd << 5;
            return ((double)rnd / 4294967296.0 - 0.5) * 2e-4 * span;
        };
        for (auto &q : pts) q.x += jitter(), q.y += jitter(), q.z += jitter();

        // Initial outward-oriented tetrahedron (i0, i1, i2, i3).
        if (ddot(dsub(pts[i3], pts[i0]), n0) > 0.0) std::swap(i1, i2);
        D3 interior = {(pts[i0].x + pts[i1].x + pts[i2].x + pts[i3].x) * 0.25,
                       (pts[i0].y + pts[i1].y + pts[i2].y + pts[i3].y) * 0.25,
                       (pts[i0].z + pts[i1].z + pts[i2].z + pts[i3].z) * 0.25};

        struct Face {
            int v[3];
            D3 n;
            double d;
            bool alive;
        };
        std::vector<Face> faces;
        faces.reserve((size_t)n * 4);
        auto add_face = [&](int a, int b, int c) { // seen from outside: counterclockwise
            D3 cr = dcross(dsub(pts[b], pts[a]), dsub(pts[c], pts[a]));
            const double cl = std::sqrt(std::max(dlen2(cr), 1e-300));
            D3 fn = {cr.x / cl, cr.y / cl, cr.z / cl};
            faces.push_back({{a, b, c}, fn, ddot(fn, pts[a]), true});
        };
        add_face(i0, i1, i2);
        add_face(i0, i3, i1);
        add_face(i1, i3, i2);
        add_face(i2, i3, i0);

        // Process remaining vertices farthest-first for clean, monotonic hull expansion.
        std::vector<int> order;
        order.reserve((size_t)n);
        for (int i = 0; i < n; i++)
            if (i != i0 && i != i1 && i != i2 && i != i3) order.push_back(i);
        std::sort(order.begin(), order.end(), [&](int a, int b) {
            return dlen2(dsub(pts[a], interior)) > dlen2(dsub(pts[b], interior));
        });

        std::vector<std::pair<int, int>> edges;
        for (int idx : order) {
            const D3 &p = pts[idx];
            edges.clear();
            bool any = false;
            for (auto &f : faces) {
                if (!f.alive) continue;
                if (ddot(f.n, p) - f.d > 0.0) {
                    f.alive = false;
                    any = true;
                    edges.push_back({f.v[0], f.v[1]});
                    edges.push_back({f.v[1], f.v[2]});
                    edges.push_back({f.v[2], f.v[0]});
                }
            }
            if (!any) continue;
            // Horizon edges are directed edges (u, v) whose reverse (v, u) is not also in the deleted set.
            for (const auto &e : edges) {
                bool shared = false;
                for (const auto &o : edges)
                    if (o.first == e.second && o.second == e.first) { shared = true; break; }
                if (!shared) add_face(e.first, e.second, idx);
            }
        }

        pts = exact;
        for (const auto &f : faces)
            if (f.alive) emit_d(f.v[0], f.v[1], f.v[2]);
    }

    static Vec3 rv3(Reader &r) {
        f32 x = r.f32_(), y = r.f32_(), z = r.f32_();
        return v3(x, y, z);
    }
    static Vec3 rv4(Reader &r) {
        Vec3 v = rv3(r);
        r.f32_();
        return v;
    }

    void shape_(s32 b, const M34 &m, int depth) {
        if (!valid(b) || depth > 16) return;
        const std::string &t = type(b);
        st_.shapes[t]++;
        desc_ += " " + t;
        Reader r = block(b);
        if (t == "bhkMoppBvTreeShape") {
            s32 child = r.s32_();
            shape_(child, m, depth + 1);
        } else if (t == "bhkListShape") {
            u32 n = r.u32_();
            if (n > 100000) throw ParseError("bad list shape count");
            std::vector<s32> ch(n);
            for (auto &c : ch) c = r.s32_();
            for (s32 c : ch) shape_(c, m, depth + 1);
        } else if (t == "bhkConvexListShape") {
            u32 n = r.u32_();
            if (n > 100000) throw ParseError("bad convex list count");
            std::vector<s32> ch(n);
            for (auto &c : ch) c = r.s32_();
            for (s32 c : ch) shape_(c, m, depth + 1);
        } else if (t == "bhkConvexTransformShape" || t == "bhkTransformShape") {
            s32 child = r.s32_();
            r.u32_();  // material
            r.f32_();  // radius
            r.skip(8);
            f32 f[16];
            for (f32 &v : f) v = r.f32_();
            check_consumed(r, b);
            M34 x;  // hkTransform stored column-major (4 columns: 3 rotation axes + translation)
            for (int i = 0; i < 3; i++) {
                for (int j = 0; j < 3; j++) x.m[i * 4 + j] = f[j * 4 + i];
                x.m[i * 4 + 3] = f[12 + i];
            }
            shape_(child, M34::mul(m, x), depth + 1);
        } else if (t == "bhkBoxShape") {
            u32 mat = r.u32_();
            skin_ = std::max(skin_, r.f32_() * kHavokScale);
            r.skip(8);
            Vec3 h = rv3(r);
            r.f32_();
            check_consumed(r, b);
            box(h, m, mat);
        } else if (t == "bhkSphereShape") {
            u32 mat = r.u32_();
            f32 rad = r.f32_();
            check_consumed(r, b);
            capsule(v3(0, 0, 0), v3(0, 0, 0), rad, m, mat);
        } else if (t == "bhkCapsuleShape") {
            u32 mat = r.u32_();
            f32 rad = r.f32_();
            r.skip(8);
            Vec3 p0 = rv3(r);
            r.f32_();
            Vec3 p1 = rv3(r);
            r.f32_();
            check_consumed(r, b);
            capsule(p0, p1, rad, m, mat);
        } else if (t == "bhkMultiSphereShape") {
            u32 mat = r.u32_();
            r.f32_();
            r.skip(8);
            u32 n = r.u32_();
            if (n > 10000) throw ParseError("bad multisphere count");
            for (u32 i = 0; i < n; i++) {
                Vec3 c = rv3(r);
                f32 rad = r.f32_();
                capsule(c, c, rad, m, mat);
            }
            check_consumed(r, b);
        } else if (t == "bhkConvexVerticesShape") {
            u32 mat = r.u32_();
            skin_ = std::max(skin_, r.f32_() * kHavokScale);
            r.skip(24);
            u32 nv = r.u32_();
            if (nv > 100000) throw ParseError("bad convex vertex count");
            std::vector<Vec3> vs(nv);
            for (auto &v : vs) v = rv4(r);
            u32 np = r.u32_();
            if (np > 100000) throw ParseError("bad convex plane count");
            std::vector<std::array<f32, 4>> pl(np);
            for (auto &p : pl)
                for (f32 &v : p) v = r.f32_();
            check_consumed(r, b);
            convex(vs, pl, m, mat);
        } else if (t == "bhkPackedNiTriStripsShape") {
            r.u32_();  // user data
            r.u32_();  // unused
            r.f32_();  // radius
            r.u32_();  // unused
            Vec3 sc = rv4(r);
            r.f32_();
            rv4(r);
            s32 data = r.s32_();
            check_consumed(r, b);
            M34 ms = m;
            if (std::fabs(sc.x - 1) > 1e-6f || std::fabs(sc.y - 1) > 1e-6f || std::fabs(sc.z - 1) > 1e-6f) {
                M34 s;
                s.m[0] = sc.x; s.m[5] = sc.y; s.m[10] = sc.z;
                if (sc.x != 0 && sc.y != 0 && sc.z != 0) ms = M34::mul(m, s);
            }
            if (valid(data) && type(data) == "hkPackedNiTriStripsData") packed_data(data, ms);
            else unsupported("bhkPackedNiTriStripsShape(no data)");
        } else if (t == "bhkNiTriStripsShape") {
            u32 mat = r.u32_();
            r.f32_();     // radius
            r.skip(20);   // unused
            r.u32_();     // grow by
            Vec3 sc = rv4(r);
            u32 n = r.u32_();
            if (n > 10000) throw ParseError("bad strips data count");
            std::vector<s32> data(n);
            for (auto &d : data) d = r.s32_();
            u32 nf = r.u32_();
            if (nf > 10000) throw ParseError("bad strips filter count");
            std::vector<u8> layers(nf);
            for (auto &l : layers) { l = r.u8_(); r.u8_(); r.u16_(); }
            check_consumed(r, b);
            // The vertices of the (legacy, Oblivion-era) NiTriStripsData are in game units, not Havok units
            // (the only vanilla instance in the converted set lines up with its render mesh this way).
            M34 ms = M34::mul(m, M34::scale(1.f / kHavokScale));
            if (sc.x != 0 && sc.y != 0 && sc.z != 0) {
                M34 s;
                s.m[0] = sc.x; s.m[5] = sc.y; s.m[10] = sc.z;
                ms = M34::mul(ms, s);
            }
            for (u32 i = 0; i < n; i++) {
                if (!valid(data[i]) || type(data[i]) != "NiTriStripsData") { unsupported("bhkNiTriStripsShape(data)"); continue; }
                u8 l = (i < layers.size() && layers[i]) ? layers[i] : layer_;
                tri_strips_data(data[i], ms, mat, l);
            }
        } else if (t == "bhkCompressedMeshShape") {
            r.s32_();  // target
            r.u32_();  // user data
            r.f32_();  // radius
            r.f32_();
            Vec3 sc = rv4(r);    // scale
            r.f32_();
            Vec3 sc2 = rv4(r);   // scale copy
            s32 data = r.s32_();
            check_consumed(r, b);
            if (sc.x == 0 && sc.y == 0 && sc.z == 0) sc = sc2;
            M34 ms = m;
            if (sc.x != 0 && sc.y != 0 && sc.z != 0) {
                M34 s;
                s.m[0] = sc.x; s.m[5] = sc.y; s.m[10] = sc.z;
                ms = M34::mul(ms, s);
            }
            if (valid(data) && type(data) == "bhkCompressedMeshShapeData") cms_data(data, ms);
            else unsupported("bhkCompressedMeshShape(no data)");
        } else {
            unsupported(t);
        }
    }

    // NiTriStripsData (20.2.0.7, bsver 83) used by bhkNiTriStripsShape: vertices in Havok units.
    void tri_strips_data(s32 b, const M34 &m, u32 mat, u8 layer) {
        st_.shapes["NiTriStripsData(havok)"]++;
        Reader r = block(b);
        r.s32_();
        u32 nv = r.u16_();
        r.u8_(); r.u8_();
        std::vector<Vec3> vs;
        if (r.u8_()) {
            vs.resize(nv);
            for (auto &v : vs) v = rv3(r);
        }
        u16 vflags = r.u16_();
        r.u32_();  // material CRC
        if (r.u8_()) {
            r.skip((size_t)nv * 12);
            if (vflags & 0x1000) r.skip((size_t)nv * 24);
        }
        r.skip(16);
        if (r.u8_()) r.skip((size_t)nv * 16);
        r.skip((size_t)(vflags & 1) * nv * 8);
        r.u16_();
        r.s32_();
        r.u16_();  // num triangles
        u32 ns = r.u16_();
        std::vector<u16> lens(ns);
        for (auto &l : lens) l = r.u16_();
        if (r.u8_()) {
            for (u32 s = 0; s < ns; s++) {
                std::vector<u16> st(lens[s]);
                for (auto &v : st) {
                    v = r.u16_();
                    if (v >= vs.size()) throw ParseError("havok strip index out of range");
                }
                for (size_t i = 2; i < st.size(); i++) {
                    u16 a = st[i - 2], bb = st[i - 1], c = st[i];
                    if (i & 1) std::swap(bb, c);
                    if (a == bb || bb == c || a == c) continue;
                    emit(vs[a], vs[bb], vs[c], m, mat, layer);
                }
            }
        }
        check_consumed(r, b);
    }

    void packed_data(s32 b, const M34 &m) {
        part_++;
        st_.shapes["hkPackedNiTriStripsData"]++;
        Reader r = block(b);
        u32 nt = r.u32_();
        if (nt > 10000000) throw ParseError("bad packed tri count");
        std::vector<std::array<u16, 3>> tris(nt);
        for (auto &t : tris) {
            t[0] = r.u16_(); t[1] = r.u16_(); t[2] = r.u16_();
            r.u16_();  // welding info
        }
        u32 nv = r.u32_();
        if (nv > 10000000) throw ParseError("bad packed vertex count");
        bool compressed = r.u8_() != 0;
        std::vector<Vec3> vs(nv);
        for (auto &v : vs) {
            if (compressed) {
                f32 x = f16_to_f32(r.u16_()), y = f16_to_f32(r.u16_()), z = f16_to_f32(r.u16_());
                v = v3(x, y, z);
            } else {
                v = rv3(r);
            }
        }
        u32 nsub = r.u16_();
        struct Sub { u8 layer; u32 nverts, mat; };
        std::vector<Sub> subs(nsub);
        for (auto &s : subs) {
            s.layer = r.u8_();
            r.u8_();
            r.u16_();
            s.nverts = r.u32_();
            s.mat = r.u32_();
        }
        check_consumed(r, b);
        // subshape i owns vertices [sum(n<i), sum(n<=i))
        std::vector<u32> start;
        u32 acc = 0;
        for (auto &s : subs) { start.push_back(acc); acc += s.nverts; }
        for (auto &t : tris) {
            if (t[0] >= nv || t[1] >= nv || t[2] >= nv) throw ParseError("packed tri index out of range");
            u32 si = 0;
            while (si + 1 < subs.size() && t[0] >= start[si + 1]) si++;
            u32 mat = subs.empty() ? 0 : subs[si].mat;
            u8 layer = layer_;
            if (!subs.empty() && subs[si].layer) layer = subs[si].layer;
            emit(vs[t[0]], vs[t[1]], vs[t[2]], m, mat, layer);
        }
    }

    void cms_data(s32 b, const M34 &m) {
        st_.shapes["bhkCompressedMeshShapeData"]++;
        Reader r = block(b);
        r.u32_(); r.u32_(); r.u32_(); r.u32_();  // bits per index / windex, masks
        f32 error = r.f32_();
        rv4(r); rv4(r);  // bounds
        r.u8_(); r.u8_();  // welding type, material type
        for (int k = 0; k < 3; k++) {  // 32/16/8-bit material tables (unused in Skyrim)
            u32 n = r.u32_();
            if (n > 1000000) throw ParseError("bad cms material table");
            r.skip((size_t)n * 4);
        }
        u32 ncm = r.u32_();
        if (ncm > 1000000) throw ParseError("bad cms chunk material count");
        struct CMat { u32 mat; u8 layer; };
        std::vector<CMat> cmats(ncm);
        for (auto &c : cmats) {
            c.mat = r.u32_();
            c.layer = r.u8_();
            r.u8_();
            r.u16_();
        }
        r.u32_();  // named materials
        u32 nxf = r.u32_();
        if (nxf > 1000000) throw ParseError("bad cms transform count");
        std::vector<M34> xfs(nxf);
        for (auto &x : xfs) {
            f32 t[4], q[4];
            for (f32 &v : t) v = r.f32_();
            for (f32 &v : q) v = r.f32_();
            x = M34::quat_trans(q, t);
        }
        u32 nbv = r.u32_();
        if (nbv > 10000000) throw ParseError("bad cms big vertex count");
        std::vector<Vec3> bv(nbv);
        for (auto &v : bv) v = rv4(r);
        u32 nbt = r.u32_();
        if (nbt > 10000000) throw ParseError("bad cms big tri count");
        for (u32 i = 0; i < nbt; i++) {
            u16 a = r.u16_(), bb = r.u16_(), c = r.u16_();
            u32 mi = r.u32_();
            r.u16_();  // welding
            if (a >= nbv || bb >= nbv || c >= nbv) throw ParseError("cms big tri index out of range");
            u32 mat = mi < cmats.size() ? cmats[mi].mat : 0;
            u8 layer = (mi < cmats.size() && cmats[mi].layer) ? cmats[mi].layer : layer_;
            emit(bv[a], bv[bb], bv[c], m, mat, layer);
        }
        u32 nch = r.u32_();
        if (nch > 1000000) throw ParseError("bad cms chunk count");
        for (u32 ci = 0; ci < nch; ci++) {
            Vec3 tr = rv4(r);
            u32 mi = r.u32_();
            r.u16_();  // reference
            u16 ti = r.u16_();
            u32 nq = r.u32_();
            if (nq > 10000000 || nq % 3) throw ParseError("bad cms chunk vertex count");
            std::vector<Vec3> vs(nq / 3);
            for (auto &v : vs) {
                u16 x = r.u16_(), y = r.u16_(), z = r.u16_();
                v = add(v3(x * error, y * error, z * error), tr);
                if (ti < xfs.size()) {
                    f32 p[3] = {v.x, v.y, v.z}, o[3];
                    xfs[ti].point(p, o);
                    v = v3(o[0], o[1], o[2]);
                }
            }
            u32 ni = r.u32_();
            if (ni > 10000000) throw ParseError("bad cms chunk index count");
            std::vector<u16> idx(ni);
            for (auto &i : idx) i = r.u16_();
            u32 ns = r.u32_();
            if (ns > 10000000) throw ParseError("bad cms chunk strip count");
            std::vector<u16> strips(ns);
            for (auto &s : strips) s = r.u16_();
            u32 nw = r.u32_();
            if (nw > 10000000) throw ParseError("bad cms welding count");
            r.skip((size_t)nw * 2);
            u32 mat = mi < cmats.size() ? cmats[mi].mat : 0;
            u8 layer = (mi < cmats.size() && cmats[mi].layer) ? cmats[mi].layer : layer_;
            auto tri = [&](u32 a, u32 bb, u32 c) {
                if (a >= vs.size() || bb >= vs.size() || c >= vs.size()) throw ParseError("cms chunk index out of range");
                if (a == bb || bb == c || a == c) { st_.degenerate++; return; }
                emit(vs[a], vs[bb], vs[c], m, mat, layer);
            };
            size_t o = 0;
            for (u16 L : strips) {  // strips first...
                if (o + L > idx.size()) throw ParseError("cms strip overrun");
                for (u32 k = 0; k + 2 < L; k++) {
                    if (k & 1) tri(idx[o + k + 1], idx[o + k], idx[o + k + 2]);
                    else tri(idx[o + k], idx[o + k + 1], idx[o + k + 2]);
                }
                o += L;
            }
            for (; o + 2 < idx.size(); o += 3) tri(idx[o], idx[o + 1], idx[o + 2]);  // ...then a list
        }
        r.u32_();  // num convex piece A
        check_consumed(r, b);
    }
};

}  // namespace

bool extract_collision(const NifFile &nif, const u8 *data, size_t size, const ColOptions &opt, ColSoup &out,
                       ColStats &st, std::string &err) {
    try {
        Extractor e(nif, data, size, opt, out, st);
        e.run();
    } catch (const std::exception &ex) {
        err = ex.what();
        return false;
    }
    return true;
}

namespace {

struct Part {
    std::vector<f32> verts;
    std::vector<u16> idx;
    std::vector<u8> tmat;  // per triangle, index into the payload material table
};

}  // namespace

bool build_collision_payload(const ColSoup &soup, std::vector<u8> &payload, ColStats &st, std::string &err) {
    payload.clear();
    size_t nt = soup.material.size();
    // material table (u8 indices)
    std::vector<u32> mats;
    std::unordered_map<u32, u8> mat_index;
    std::vector<u8> tri_mat(nt);
    u64 layer_mask = 0;
    u32 flags = 0;
    // weld + drop degenerate (exact float match after transform)
    struct Key {
        u32 x, y, z;
        bool operator==(const Key &o) const { return x == o.x && y == o.y && z == o.z; }
    };
    struct KeyHash {
        size_t operator()(const Key &k) const { return (size_t)osk_fnv1a64(&k, sizeof k, OSK_FNV64_OFFSET); }
    };
    std::unordered_map<Key, u32, KeyHash> weld;
    std::vector<f32> verts;
    std::vector<u32> tris;
    std::vector<u32> tri_src;
    for (size_t t = 0; t < nt; t++) {
        u32 id[3];
        for (int k = 0; k < 3; k++) {
            const f32 *p = &soup.verts[(t * 3 + k) * 3];
            Key key;
            std::memcpy(&key, p, 12);
            if (key.x == 0x80000000u) key.x = 0;  // -0 == +0
            if (key.y == 0x80000000u) key.y = 0;
            if (key.z == 0x80000000u) key.z = 0;
            auto it = weld.find(key);
            if (it == weld.end()) {
                it = weld.emplace(key, (u32)(verts.size() / 3)).first;
                verts.insert(verts.end(), p, p + 3);
            }
            id[k] = it->second;
        }
        const f32 *a = &verts[id[0] * 3], *b = &verts[id[1] * 3], *c = &verts[id[2] * 3];
        Vec3 e1 = v3(b[0] - a[0], b[1] - a[1], b[2] - a[2]), e2 = v3(c[0] - a[0], c[1] - a[1], c[2] - a[2]);
        if (id[0] == id[1] || id[1] == id[2] || id[0] == id[2] || len(cross(e1, e2)) < 1e-6f) {
            st.degenerate++;
            continue;
        }
        tris.insert(tris.end(), {id[0], id[1], id[2]});
        tri_src.push_back((u32)t);
        u32 m = soup.material[t];
        auto mi = mat_index.find(m);
        if (mi == mat_index.end()) {
            if (mats.size() >= 255) {
                st.warnings.push_back("more than 255 havok materials; extra mapped to index 0");
                mi = mat_index.emplace(m, 0).first;
            } else {
                mi = mat_index.emplace(m, (u8)mats.size()).first;
                mats.push_back(m);
            }
        }
        tri_mat[t] = mi->second;
        u8 l = soup.layer[t];
        if (l < 64) layer_mask |= 1ull << l;
        if (l == SKL_ANIMSTATIC) flags |= OSK_COLX_HAS_ANIMSTATIC;
        if (l == SKL_STAIRHELPER) flags |= OSK_COLX_HAS_STAIRHELPER;
        st.materials[m]++;
    }
    u32 ntris = (u32)(tris.size() / 3);
    if (!ntris) return true;
    st.out_tris = ntris;
    st.out_verts = (u32)(verts.size() / 3);
    f32 tmin[3] = {1e30f, 1e30f, 1e30f}, tmax[3] = {-1e30f, -1e30f, -1e30f};
    for (size_t i = 0; i < verts.size(); i += 3)
        for (int k = 0; k < 3; k++) {
            tmin[k] = std::min(tmin[k], verts[i + k]);
            tmax[k] = std::max(tmax[k], verts[i + k]);
        }
    std::memcpy(st.min, tmin, 12);
    std::memcpy(st.max, tmax, 12);
    st.has_bounds = true;

    // split into parts of <= 65535 vertices (spatially: triangles sorted by centroid on the longest axis)
    std::vector<Part> parts;
    if (verts.size() / 3 <= 65535) {
        Part p;
        p.verts = verts;
        p.idx.assign(tris.begin(), tris.end());
        for (u32 t = 0; t < ntris; t++) p.tmat.push_back(tri_mat[tri_src[t]]);
        parts.push_back(std::move(p));
    } else {
        int ax = 0;
        for (int k = 1; k < 3; k++)
            if (tmax[k] - tmin[k] > tmax[ax] - tmin[ax]) ax = k;
        std::vector<u32> order(ntris);
        for (u32 i = 0; i < ntris; i++) order[i] = i;
        auto cen = [&](u32 t) {
            return verts[tris[t * 3] * 3 + ax] + verts[tris[t * 3 + 1] * 3 + ax] + verts[tris[t * 3 + 2] * 3 + ax];
        };
        std::stable_sort(order.begin(), order.end(), [&](u32 a, u32 b) { return cen(a) < cen(b); });
        Part cur;
        std::unordered_map<u32, u16> remap;
        for (u32 t : order) {
            u32 need = 0;
            for (int k = 0; k < 3; k++) need += remap.count(tris[t * 3 + k]) ? 0 : 1;
            if (remap.size() + need > 65535) {
                parts.push_back(std::move(cur));
                cur = Part();
                remap.clear();
            }
            for (int k = 0; k < 3; k++) {
                u32 v = tris[t * 3 + k];
                auto it = remap.find(v);
                if (it == remap.end()) {
                    it = remap.emplace(v, (u16)(cur.verts.size() / 3)).first;
                    cur.verts.insert(cur.verts.end(), &verts[v * 3], &verts[v * 3] + 3);
                }
                cur.idx.push_back(it->second);
            }
            cur.tmat.push_back(tri_mat[tri_src[t]]);
        }
        if (!cur.idx.empty()) parts.push_back(std::move(cur));
    }
    if (parts.size() > 65535) { err = "too many collision parts"; return false; }
    st.parts = (u32)parts.size();

    std::vector<size_t> part_start;
    for (size_t pi = 0; pi < parts.size(); pi++) {
        Part &p = parts[pi];
        u32 pv = (u32)(p.verts.size() / 3), pt = (u32)(p.idx.size() / 3);
        size_t cap = osk_colshape_size(pv, pt);
        std::vector<u8> mem(cap + 16);
        std::vector<u32> scratch(pt);
        void *base = (void *)OSK_ALIGN_UP((uintptr_t)mem.data(), (uintptr_t)16);
        const OskColShape *s = osk_colshape_build(base, cap, p.verts.data(), pv, p.idx.data(), pt, scratch.data(),
                                                  scratch.size() * 4);
        if (!s) { err = fmt("osk_colshape_build failed (part %zu: %u verts, %u tris)", pi, pv, pt); return false; }
        size_t blob = s->index_offset + (size_t)pt * 6;
        // recover per-triangle materials in BVH leaf order (indices are copied verbatim by the builder)
        const u16 *li = (const u16 *)((const u8 *)s + s->index_offset);
        std::unordered_map<u64, std::vector<u32>> by_tri;
        for (u32 t = 0; t < pt; t++) {
            u64 k = (u64)p.idx[t * 3] | ((u64)p.idx[t * 3 + 1] << 16) | ((u64)p.idx[t * 3 + 2] << 32);
            by_tri[k].push_back(t);
        }
        std::vector<u8> leaf_mat(pt);
        for (u32 t = 0; t < pt; t++) {
            u64 k = (u64)li[t * 3] | ((u64)li[t * 3 + 1] << 16) | ((u64)li[t * 3 + 2] << 32);
            auto &v = by_tri[k];
            if (v.empty()) { err = "BVH triangle order recovery failed"; return false; }
            leaf_mat[t] = p.tmat[v.back()];
            v.pop_back();
        }
        size_t start = OSK_ALIGN_UP(payload.size(), (size_t)16);
        part_start.push_back(start);
        payload.resize(start);
        payload.insert(payload.end(), (const u8 *)s, (const u8 *)s + blob);
        size_t ext_off = OSK_ALIGN_UP(payload.size(), (size_t)4);
        payload.resize(ext_off + sizeof(OskColShapeExt));
        size_t mat_off = payload.size();
        payload.insert(payload.end(), (const u8 *)mats.data(), (const u8 *)(mats.data() + mats.size()));
        size_t tm_off = payload.size();
        payload.insert(payload.end(), leaf_mat.begin(), leaf_mat.end());
        OskColShapeExt x{};
        x.magic = OSK_COLEXT_MAGIC;
        x.version = OSK_COLEXT_VERSION;
        x.part_index = (u16)pi;
        x.part_count = (u16)parts.size();
        x.material_count = (u16)mats.size();
        x.next_part_offset = 0;  // patched below
        x.material_offset = (u32)(mat_off - start);
        x.tri_material_offset = (u32)(tm_off - start);
        x.flags = flags;
        x.layer_mask_lo = (u32)layer_mask;
        x.layer_mask_hi = (u32)(layer_mask >> 32);
        x.total_tri_count = ntris;
        std::memcpy(x.total_min, tmin, 12);
        std::memcpy(x.total_max, tmax, 12);
        std::memcpy(&payload[ext_off], &x, sizeof x);
        OskColShape hdr;
        std::memcpy(&hdr, &payload[start], sizeof hdr);
        hdr.ext_offset = (u32)(ext_off - start);
        std::memcpy(&payload[start], &hdr, sizeof hdr);
    }
    payload.resize(OSK_ALIGN_UP(payload.size(), (size_t)16));
    for (size_t pi = 0; pi + 1 < part_start.size(); pi++) {
        OskColShape hdr;
        std::memcpy(&hdr, &payload[part_start[pi]], sizeof hdr);
        OskColShapeExt x;
        std::memcpy(&x, &payload[part_start[pi] + hdr.ext_offset], sizeof x);
        x.next_part_offset = (u32)(part_start[pi + 1] - part_start[pi]);
        std::memcpy(&payload[part_start[pi] + hdr.ext_offset], &x, sizeof x);
    }
    return true;
}

bool convert_collision(const u8 *data, size_t size, const ColOptions &opt, std::vector<u8> &payload, ColStats &st,
                       std::string &err, NifFile *nif_out) {
    NifFile local;
    NifFile &nif = nif_out ? *nif_out : local;
    NifParseOptions po;
    po.collision = true;
    if (!nif_parse(data, size, po, nif, err)) return false;
    ColSoup soup;
    if (!extract_collision(nif, data, size, opt, soup, st, err)) return false;
    st.kept_tris = (u32)soup.material.size();
    return build_collision_payload(soup, payload, st, err);
}

bool convert_collision_phantoms(const u8 *data, size_t size, const ColOptions &opt, std::vector<u8> &payload,
                                std::vector<u8> &phantom_payload, ColStats &st, std::string &err, NifFile *nif_out) {
    NifFile local;
    NifFile &nif = nif_out ? *nif_out : local;
    NifParseOptions po;
    po.collision = true;
    phantom_payload.clear();
    if (!nif_parse(data, size, po, nif, err)) return false;
    ColSoup soup;
    if (!extract_collision(nif, data, size, opt, soup, st, err)) return false;
    st.kept_tris = (u32)soup.material.size();
    if (!build_collision_payload(soup, payload, st, err)) return false;
    return build_phantom_payload(soup, phantom_payload, err);
}

bool build_phantom_payload(const ColSoup &soup, std::vector<u8> &payload, std::string &err) {
    payload.clear();
    if (soup.phantom_layer.empty()) return true;
    ColSoup ph;
    ph.verts = soup.phantom_verts;
    ph.layer = soup.phantom_layer;
    ph.material.assign(soup.phantom_layer.size(), 0u);
    ph.part.assign(soup.phantom_layer.size(), 0u);
    ColStats pst;
    if (!build_collision_payload(ph, payload, pst, err)) return false;
    // flag every part
    for (size_t off = 0; off + sizeof(OskColShape) <= payload.size();) {
        const OskColShape *s = (const OskColShape *)(payload.data() + off);
        if (!s->ext_offset || off + s->ext_offset + sizeof(OskColShapeExt) > payload.size()) break;
        OskColShapeExt *x = (OskColShapeExt *)(payload.data() + off + s->ext_offset);
        x->flags |= kColxPhantom;
        if (!x->next_part_offset) break;
        off += x->next_part_offset;
    }
    return true;
}

std::string validate_oskh(const u8 *p, size_t n, u32 *total_tris) {
    if ((uintptr_t)p & 3) return "payload not 4-byte aligned";
    size_t off = 0;
    u32 parts = 0, count = 0, tris = 0;
    for (;;) {
        if (off + sizeof(OskColShape) > n) return "part header out of range";
        const OskColShape *s = (const OskColShape *)(p + off);
        size_t left = n - off;
        if (s->magic != OSK_COLSHAPE_MAGIC) return "bad OskColShape magic";
        if (!s->tri_count || !s->vert_count || s->vert_count > 65535 || !s->node_count) return "bad shape counts";
        if (s->node_offset < sizeof(OskColShape) || (s->node_offset & 3) ||
            (size_t)s->node_offset + (size_t)s->node_count * sizeof(OskColNode) > left)
            return "node array out of range";
        if ((s->vert_offset & 3) || (size_t)s->vert_offset + (size_t)s->vert_count * 12 > left) return "verts out of range";
        if ((s->index_offset & 1) || (size_t)s->index_offset + (size_t)s->tri_count * 6 > left) return "indices out of range";
        const u16 *idx = (const u16 *)(p + off + s->index_offset);
        for (u32 i = 0; i < s->tri_count * 3; i++)
            if (idx[i] >= s->vert_count) return "index out of range";
        const OskColNode *nodes = (const OskColNode *)(p + off + s->node_offset);
        u32 leaf_tris = 0;
        for (u32 i = 0; i < s->node_count; i++) {
            const OskColNode &nd = nodes[i];
            if (nd.count) {
                if ((u64)nd.first + nd.count > s->tri_count) return "leaf range out of bounds";
                leaf_tris += nd.count;
            } else if (nd.first <= i || nd.first >= s->node_count) {
                return "bad inner node child";
            }
        }
        if (leaf_tris != s->tri_count) return "BVH leaves do not cover all triangles exactly once";
        if (!s->ext_offset) return "missing OskColShapeExt";
        if ((s->ext_offset & 3) || (size_t)s->ext_offset + sizeof(OskColShapeExt) > left) return "ext out of range";
        const OskColShapeExt *x = (const OskColShapeExt *)(p + off + s->ext_offset);
        if (x->magic != OSK_COLEXT_MAGIC || x->version != OSK_COLEXT_VERSION) return "bad ext magic/version";
        if (x->part_index != parts) return "bad part index";
        if (parts == 0) count = x->part_count;
        else if (x->part_count != count) return "inconsistent part count";
        if ((x->material_offset & 3) || (size_t)x->material_offset + (size_t)x->material_count * 4 > left)
            return "material table out of range";
        if ((size_t)x->tri_material_offset + s->tri_count > left) return "tri materials out of range";
        const u8 *tm = p + off + x->tri_material_offset;
        for (u32 i = 0; i < s->tri_count; i++)
            if (x->material_count && tm[i] >= x->material_count) return "tri material out of range";
        tris += s->tri_count;
        parts++;
        if (!x->next_part_offset) {
            if (parts != count) return "part chain shorter than part_count";
            if (tris != x->total_tri_count) return "total_tri_count mismatch";
            break;
        }
        if ((x->next_part_offset & 15) || x->next_part_offset >= left) return "bad next part offset";
        off += x->next_part_offset;
    }
    if (total_tris) *total_tris = tris;
    return std::string();
}

}  // namespace oska
