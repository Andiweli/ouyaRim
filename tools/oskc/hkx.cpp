// Havok 2010 packfile reader + hkaSplineCompressedAnimation decoder. See hkx.h.
//
// Packfile layout (hkPackfileHeader, 64 bytes):
//   +0 u32 magic0 0x57E0E057, +4 u32 magic1 0x10C0C010, +8 s32 userTag, +12 s32 fileVersion (8 for 2010.x)
//   +16 u8 layoutRules[4] = {bytesInPointer, littleEndian, reusePaddingOptimization, emptyBaseClassOptimization}
//   +20 s32 numSections, +24 s32 contentsSectionIndex, +28 s32 contentsSectionOffset,
//   +32 s32 contentsClassNameSectionIndex, +36 s32 contentsClassNameSectionOffset,
//   +40 char contentsVersion[16], +56 u32 flags, +60 u32 pad
// Section headers (48 bytes each, from 0x40): char tag[19] + NUL, then u32 absoluteDataStart and
//   local/global/virtual/exports/imports/end offsets (relative to absoluteDataStart).
// Fixups (in the data section): local  = {s32 src, u32 dst}           (pointer inside the section)
//                               global = {s32 src, s32 sec, u32 dst}  (pointer to another object)
//                               virtual= {s32 src, s32 sec, u32 name} (object start + class name offset)
//   src == -1 marks padding entries.
#include "hkx.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace oskanim {

// ------------------------------------------------------------------------------------------------
// packfile
// ------------------------------------------------------------------------------------------------
u32 HkxPack::u32_at(u32 off) const {
    if (!in_range(off, 4)) return 0;
    u32 v;
    std::memcpy(&v, data_.data() + off, 4);
    return v;
}
u16 HkxPack::u16_at(u32 off) const {
    if (!in_range(off, 2)) return 0;
    u16 v;
    std::memcpy(&v, data_.data() + off, 2);
    return v;
}
u8 HkxPack::u8_at(u32 off) const { return in_range(off, 1) ? data_[off] : 0; }
f32 HkxPack::f32_at(u32 off) const {
    u32 v = u32_at(off);
    f32 f;
    std::memcpy(&f, &v, 4);
    return f;
}

bool HkxPack::array(u32 off, u32 &dst, u32 &count) const {
    count = u32_at(off + ptr_);
    auto it = local_.find(off);
    dst = it == local_.end() ? 0 : it->second;
    if (count && !dst) return false;
    return true;
}

u32 HkxPack::ptr(u32 off) const {
    auto it = global_.find(off);
    return it == global_.end() ? 0 : it->second;
}

std::string HkxPack::str(u32 off) const {
    auto it = local_.find(off);
    if (it == local_.end()) return std::string();
    u32 p = it->second;
    std::string s;
    while (p < data_.size() && data_[p]) s.push_back((char)data_[p++]);
    return s;
}

std::vector<std::pair<u32, std::string>> HkxPack::strings_in(u32 begin, u32 end) const {
    std::vector<std::pair<u32, std::string>> r;
    for (auto &l : local_)
        if (l.first >= begin && l.first < end) r.push_back({l.first, str(l.first)});
    std::sort(r.begin(), r.end());
    return r;
}

u32 HkxPack::object_end(u32 obj) const {
    auto it = objects_.upper_bound(obj);
    if (it != objects_.end()) return it->first;
    for (auto &s : sections_)
        if (s.tag == "__data__") return s.start + s.local;
    return obj;
}

std::vector<u32> HkxPack::of_class(const std::string &cls) const {
    std::vector<u32> r;
    for (auto &o : objects_)
        if (o.second == cls) r.push_back(o.first);
    return r;
}

const char *HkxPack::class_of(u32 obj) const {
    auto it = objects_.find(obj);
    return it == objects_.end() ? nullptr : it->second.c_str();
}

bool HkxPack::parse(std::vector<u8> data, std::string *err) {
    data_ = std::move(data);
    auto fail = [&](const std::string &m) { if (err) *err = m; return false; };
    if (data_.size() < 64) return fail("hkx: file too small");
    if (u32_at(0) != 0x57E0E057u || u32_at(4) != 0x10C0C010u) return fail("hkx: bad magic (not a binary packfile)");
    s32 file_version = s32_at(12);
    ptr_ = data_[16];
    if (data_[17] != 1) return fail("hkx: big-endian packfile unsupported");
    if (ptr_ != 4 && ptr_ != 8) return fail("hkx: bad pointer size");
    if (file_version < 5 || file_version > 11) return fail("hkx: unsupported packfile version " + std::to_string(file_version));
    s32 nsec = s32_at(20);
    s32 contents_sec = s32_at(24), contents_off = s32_at(28);
    version_.assign((const char *)data_.data() + 40, strnlen((const char *)data_.data() + 40, 16));
    u32 hdr_size = 64;
    u32 sec_size = file_version >= 11 ? 64 : 48;
    if (file_version >= 11) hdr_size += u16_at(62) /* padding size */;
    if (nsec <= 0 || nsec > 16 || hdr_size + (u64)nsec * sec_size > data_.size()) return fail("hkx: bad section count");
    for (s32 i = 0; i < nsec; i++) {
        u32 h = hdr_size + (u32)i * sec_size;
        HkxSection s;
        s.tag.assign((const char *)data_.data() + h, strnlen((const char *)data_.data() + h, 19));
        s.start = u32_at(h + 20);
        s.local = u32_at(h + 24);
        s.global = u32_at(h + 28);
        s.virt = u32_at(h + 32);
        s.exports = u32_at(h + 36);
        s.imports = u32_at(h + 40);
        s.end = u32_at(h + 44);
        if (!in_range(s.start, s.end)) return fail("hkx: section '" + s.tag + "' out of range");
        if (!(s.local <= s.global && s.global <= s.virt && s.virt <= s.exports && s.exports <= s.imports &&
              s.imports <= s.end))
            return fail("hkx: section '" + s.tag + "' has unordered fixup tables");
        sections_.push_back(s);
    }
    int data_idx = -1, names_idx = -1;
    for (size_t i = 0; i < sections_.size(); i++) {
        if (sections_[i].tag == "__data__") data_idx = (int)i;
        if (sections_[i].tag == "__classnames__") names_idx = (int)i;
    }
    if (data_idx < 0 || names_idx < 0) return fail("hkx: missing __data__ or __classnames__ section");
    const HkxSection &d = sections_[data_idx];
    const HkxSection &cn = sections_[names_idx];
    auto sec_start = [&](s32 idx) -> s64 { return (idx >= 0 && idx < nsec) ? (s64)sections_[idx].start : -1; };
    for (u32 o = d.local; o + 8 <= d.global; o += 8) {
        s32 src = s32_at(d.start + o);
        if (src < 0) continue;
        u32 dst = u32_at(d.start + o + 4);
        if ((u32)src >= d.local || dst >= d.local) return fail("hkx: local fixup out of range");
        local_[d.start + (u32)src] = d.start + dst;
    }
    for (u32 o = d.global; o + 12 <= d.virt; o += 12) {
        s32 src = s32_at(d.start + o);
        if (src < 0) continue;
        s64 base = sec_start(s32_at(d.start + o + 4));
        u32 dst = u32_at(d.start + o + 8);
        if (base < 0 || (u32)src >= d.local) return fail("hkx: global fixup out of range");
        global_[d.start + (u32)src] = (u32)base + dst;
    }
    for (u32 o = d.virt; o + 12 <= d.exports; o += 12) {
        s32 src = s32_at(d.start + o);
        if (src < 0) continue;
        s32 sec = s32_at(d.start + o + 4);
        u32 name = u32_at(d.start + o + 8);
        if (sec != names_idx || name >= cn.end || (u32)src >= d.local) return fail("hkx: virtual fixup out of range");
        const char *np = (const char *)data_.data() + cn.start + name;
        objects_[d.start + (u32)src] = std::string(np, strnlen(np, cn.end - name));
    }
    s64 cbase = sec_start(contents_sec);
    root_ = cbase >= 0 ? (u32)cbase + (u32)contents_off : 0;
    return true;
}

// ------------------------------------------------------------------------------------------------
// objects
// ------------------------------------------------------------------------------------------------
static u32 align_up(u32 v, u32 a) { return (v + a - 1) & ~(a - 1); }

bool hkx_read_skeletons(const HkxPack &pk, std::vector<HkxSkeleton> &out, std::string *err) {
    const u32 P = pk.ptr_size(), R = pk.refobj_size(), A = pk.arr_size();
    for (u32 o : pk.of_class("hkaSkeleton")) {
        HkxSkeleton sk;
        sk.name = pk.str(o + R);
        u32 pd, pc, bd, bc, rd, rc;
        if (!pk.array(o + R + P, pd, pc) || !pk.array(o + R + P + A, bd, bc) || !pk.array(o + R + P + 2 * A, rd, rc)) {
            if (err) *err = "hkaSkeleton: array without fixup";
            return false;
        }
        if (pc != bc || (rc && rc != bc) || !pk.in_range(pd, pc * 2) || !pk.in_range(rd, rc * 48)) {
            if (err) *err = "hkaSkeleton: inconsistent bone arrays";
            return false;
        }
        for (u32 i = 0; i < bc; i++) {
            sk.parents.push_back((s16)pk.u16_at(pd + i * 2));
            std::string n = pk.str(bd + i * 2 * P);  // hkaBone { hkStringPtr name; hkBool lockTranslation; } = 2P
            sk.bones.push_back(n.empty() ? "bone" + std::to_string(i) : n);
            HkxQs q;
            if (rc) {
                u32 b = rd + i * 48;  // hkQsTransform: vec4 translation, quat rotation, vec4 scale
                for (int k = 0; k < 3; k++) q.t[k] = pk.f32_at(b + k * 4);
                for (int k = 0; k < 4; k++) q.q[k] = pk.f32_at(b + 16 + k * 4);
                for (int k = 0; k < 3; k++) q.s[k] = pk.f32_at(b + 32 + k * 4);
            }
            sk.ref_pose.push_back(q);
        }
        for (u32 i = 0; i < bc; i++)
            if (sk.parents[i] >= (s32)i) {  // Havok requires parents before children
                if (err) *err = "hkaSkeleton: parent index not before child";
                return false;
            }
        u32 fd, fc;
        if (pk.array(o + R + P + 3 * A, fd, fc) && pk.in_range(fd, fc * 4))
            for (u32 i = 0; i < fc; i++) sk.ref_floats.push_back(pk.f32_at(fd + i * 4));
        if (pk.array(o + R + P + 4 * A, fd, fc) && pk.in_range(fd, fc * P))
            for (u32 i = 0; i < fc; i++) sk.float_slots.push_back(pk.str(fd + i * P));
        out.push_back(std::move(sk));
    }
    return true;
}

// ---- quaternion decoders ------------------------------------------------------------------
static const double kInvSqrt2 = 0.70710678118654752440;

static void insert_largest(const double v[3], int index, bool negative, double out[4]) {
    double ss = v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
    double w = std::sqrt(std::max(0.0, 1.0 - ss));
    if (negative) w = -w;
    int k = 0;
    for (int i = 0; i < 4; i++) out[i] = (i == index) ? w : v[k++];
}

void hkx_quat_threecomp48(const u8 *b, double out[4]) {
    u16 x, y, z;
    std::memcpy(&x, b, 2);
    std::memcpy(&y, b + 2, 2);
    std::memcpy(&z, b + 4, 2);
    const int mask = (1 << 15) - 1, half = mask >> 1;
    const double frac = kInvSqrt2 / half;
    double v[3] = {((x & mask) - half) * frac, ((y & mask) - half) * frac, ((z & mask) - half) * frac};
    int index = ((y >> 14) & 2) | ((x >> 15) & 1);
    insert_largest(v, index, (z >> 15) & 1, out);
}

void hkx_quat_threecomp40(const u8 *b, double out[4]) {
    u64 v = 0;
    for (int i = 0; i < 5; i++) v |= (u64)b[i] << (8 * i);
    const int mask = (1 << 12) - 1, half = mask >> 1;
    const double frac = kInvSqrt2 / half;
    double c[3];
    for (int i = 0; i < 3; i++) c[i] = ((int)((v >> (12 * i)) & mask) - half) * frac;
    insert_largest(c, (int)((v >> 36) & 3), (v >> 38) & 1, out);
}

// Smallest-three family at `bits` per component (THREECOMP24: 7, STRAIGHT16: 4); see hkx.h.
static void smallest3_decode(u32 v, int bits, double out[4]) {
    const int mask = (1 << bits) - 1, half = mask >> 1;
    const double frac = kInvSqrt2 / half;
    double c[3];
    for (int i = 0; i < 3; i++) c[i] = ((int)((v >> (bits * i)) & (u32)mask) - half) * frac;
    insert_largest(c, (int)((v >> (3 * bits)) & 3), (v >> (3 * bits + 2)) & 1, out);
}
static u32 smallest3_encode(const double q[4], int bits) {
    double n = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    if (n < 1e-12) n = 1;
    int big = 0;
    for (int i = 1; i < 4; i++)
        if (std::fabs(q[i]) > std::fabs(q[big])) big = i;
    const int mask = (1 << bits) - 1, half = mask >> 1;
    u32 v = 0;
    int k = 0;
    for (int i = 0; i < 4; i++) {
        if (i == big) continue;
        double x = q[i] / n / kInvSqrt2 * half + half;
        long c = std::lround(x);
        c = std::max(0L, std::min((long)mask, c));
        v |= (u32)c << (bits * k++);
    }
    v |= (u32)big << (3 * bits);
    if (q[big] < 0) v |= 1u << (3 * bits + 2);
    return v;
}
void hkx_quat_threecomp24(const u8 *b, double out[4]) {
    smallest3_decode((u32)b[0] | (u32)b[1] << 8 | (u32)b[2] << 16, 7, out);
}
void hkx_quat_straight16(const u8 *b, double out[4]) { smallest3_decode((u32)b[0] | (u32)b[1] << 8, 4, out); }
void hkx_quat_encode_threecomp24(const double q[4], u8 out[3]) {
    u32 v = smallest3_encode(q, 7);
    out[0] = (u8)v, out[1] = (u8)(v >> 8), out[2] = (u8)(v >> 16);
}
void hkx_quat_encode_straight16(const double q[4], u8 out[2]) {
    u32 v = smallest3_encode(q, 4);
    out[0] = (u8)v, out[1] = (u8)(v >> 8);
}

void hkx_quat_polar32(const u8 *b, double out[4]) {
    u32 v;
    std::memcpy(&v, b, 4);
    const double r_mask = (1 << 10) - 1;
    const double pi = 3.14159265358979323846;
    double r = ((v >> 18) & 0x3FF) / r_mask;
    r = 1.0 - r * r;
    double pt = (double)(v & 0x3FFFF);
    double phi = std::floor(std::sqrt(pt)), theta = 0;
    if (phi > 0) {
        theta = (pi / 4) * (pt - phi * phi) / phi;
        phi = (pi / 2) / 511.0 * phi;
    }
    double mag = std::sqrt(std::max(0.0, 1.0 - r * r));
    out[0] = std::sin(phi) * std::cos(theta) * mag;
    out[1] = std::sin(phi) * std::sin(theta) * mag;
    out[2] = std::cos(phi) * mag;
    out[3] = r;
    for (int i = 0; i < 4; i++)
        if (v & (1u << (28 + i))) out[i] = -out[i];
}

static const u32 kRotSize[6] = {4, 5, 6, 3, 2, 16};
static const u32 kRotAlign[6] = {4, 1, 2, 1, 2, 4};

// ---- spline block parsing ---------------------------------------------------------------
namespace {
struct Cursor {
    const u8 *base;
    u32 size;
    u32 p;
    bool ok = true;
    bool need(u32 n) {
        if (!ok || p + n > size) ok = false;
        return ok;
    }
    u8 u8_() { if (!need(1)) return 0; return base[p++]; }
    u16 u16_() { if (!need(2)) return 0; u16 v; std::memcpy(&v, base + p, 2); p += 2; return v; }
    f32 f32_() { if (!need(4)) return 0; f32 v; std::memcpy(&v, base + p, 4); p += 4; return v; }
    void align(u32 a) { p = align_up(p, a); }
};
}  // namespace

static bool read_knots(Cursor &c, HkxCurve &cv, u32 &ncp) {
    u32 num_items = c.u16_();
    cv.degree = c.u8_();
    u32 nk = num_items + cv.degree + 2;
    if (!c.need(nk)) return false;
    cv.knots.resize(nk);
    for (u32 i = 0; i < nk; i++) cv.knots[i] = c.base[c.p + i];
    c.p += nk;
    ncp = num_items + 1;
    return cv.degree >= 1 && cv.degree <= 3;
}

// Vector track: mask low nibble = static xyz, high nibble = spline xyz. quant 0 = 8-bit, 1 = 16-bit.
static bool read_vector(Cursor &c, u8 mask, int quant, double defv, HkxCurve &cv) {
    u8 st = mask & 7, sp = (mask >> 4) & 7;
    double val[3] = {defv, defv, defv};
    cv.dims = 3;
    if (sp) {
        u32 ncp;
        if (!read_knots(c, cv, ncp)) return false;
        c.align(4);
        double mn[3] = {0, 0, 0}, mx[3] = {0, 0, 0};
        for (int k = 0; k < 3; k++) {
            if (sp & (1 << k)) { mn[k] = c.f32_(); mx[k] = c.f32_(); }
            else if (st & (1 << k)) val[k] = c.f32_();
        }
        cv.cps.resize(ncp * 3);
        for (u32 i = 0; i < ncp; i++)
            for (int k = 0; k < 3; k++) {
                double x = val[k];
                if (sp & (1 << k)) {
                    double r = quant == 0 ? c.u8_() / 255.0 : c.u16_() / 65535.0;
                    x = mn[k] + (mx[k] - mn[k]) * r;
                }
                cv.cps[i * 3 + k] = x;
            }
        c.align(4);
        return c.ok;
    }
    for (int k = 0; k < 3; k++)
        if (st & (1 << k)) val[k] = c.f32_();
    cv.degree = 0;
    cv.cps.assign(val, val + 3);
    return c.ok;
}

// Float track: mask bit 0 = static, bit 4 = spline, bits 1..2 the quantisation (0 = 8-bit, 1 = 16-bit).
static bool read_float(Cursor &c, u8 mask, HkxCurve &cv) {
    const int quant = (mask >> 1) & 3;
    cv.dims = 1;
    if (mask & 0x10) {
        u32 ncp;
        if (quant > 1 || !read_knots(c, cv, ncp)) return false;
        c.align(4);
        const double mn = c.f32_(), mx = c.f32_();
        for (u32 i = 0; i < ncp; i++) cv.cps.push_back(mn + (mx - mn) * (quant == 0 ? c.u8_() / 255.0 : c.u16_() / 65535.0));
        c.align(4);
        return c.ok;
    }
    cv.degree = 0;
    cv.cps.assign(1, mask & 1 ? c.f32_() : 0.0);
    return c.ok;
}

static bool read_quat(Cursor &c, int quant, double q[4]) {
    if (!c.need(kRotSize[quant])) return false;
    const u8 *b = c.base + c.p;
    switch (quant) {
    case 0: hkx_quat_polar32(b, q); break;
    case 1: hkx_quat_threecomp40(b, q); break;
    case 2: hkx_quat_threecomp48(b, q); break;
    case 3: hkx_quat_threecomp24(b, q); break;
    case 4: hkx_quat_straight16(b, q); break;
    case 5: for (int k = 0; k < 4; k++) { f32 f; std::memcpy(&f, b + 4 * k, 4); q[k] = f; } break;
    default: return false;
    }
    c.p += kRotSize[quant];
    return true;
}

static bool read_rotation(Cursor &c, u8 mask, int quant, HkxCurve &cv, std::string *err) {
    cv.dims = 4;
    if (quant < 0 || quant > 5) {
        if (err) *err = "unsupported rotation quantisation " + std::to_string(quant);
        return false;
    }
    if (mask & 0xF0) {
        u32 ncp;
        if (!read_knots(c, cv, ncp)) return false;
        c.align(kRotAlign[quant]);
        cv.cps.resize(ncp * 4);
        for (u32 i = 0; i < ncp; i++)
            if (!read_quat(c, quant, &cv.cps[i * 4])) return false;
        c.align(4);
        return c.ok;
    }
    cv.degree = 0;
    cv.cps = {0, 0, 0, 1};
    if (mask & 0x0F) {
        c.align(kRotAlign[quant]);
        if (!read_quat(c, quant, cv.cps.data())) return false;
        c.align(4);
    }
    return c.ok;
}

// ---- B-spline evaluation (de Boor) -------------------------------------------------------
static void eval_curve(const HkxCurve &cv, double u, double *out) {
    const int d = cv.dims;
    if (cv.degree == 0) {
        for (int k = 0; k < d; k++) out[k] = cv.cps[k];
        return;
    }
    const int p = cv.degree;
    const int n = (int)(cv.cps.size() / d) - 1;
    const std::vector<f32> &U = cv.knots;
    int span;
    if (u >= U[n + 1]) {
        span = n;
        u = U[n + 1];
    } else {
        span = p;
        while (span < n && U[span + 1] <= u) span++;
    }
    double tmp[4][4];
    for (int j = 0; j <= p; j++)
        for (int k = 0; k < d; k++) tmp[j][k] = cv.cps[(size_t)(j + span - p) * d + k];
    for (int r = 1; r <= p; r++)
        for (int j = p; j >= r; j--) {
            int i = j + span - p;
            double den = U[i + p - r + 1] - U[i];
            double a = den != 0 ? (u - U[i]) / den : 0.0;
            for (int k = 0; k < d; k++) tmp[j][k] = (1 - a) * tmp[j - 1][k] + a * tmp[j][k];
        }
    for (int k = 0; k < d; k++) out[k] = tmp[p][k];
}

u32 HkxSplineAnim::block_at(double time, double &u) const {
    double frame = frame_duration > 0 ? time / frame_duration : 0.0;
    frame = std::max(0.0, std::min(frame, (double)(num_frames ? num_frames - 1 : 0)));
    u32 fpb = max_frames_per_block > 1 ? max_frames_per_block - 1 : 1;
    u32 b = std::min((u32)(frame / fpb), num_blocks - 1);
    u = frame - (double)b * fpb;
    return b;
}

double HkxSplineAnim::eval_float(u32 tr, double time) const {
    if (floats.empty() || tr >= num_float_tracks) return 0;
    double u, v[4];
    const u32 b = block_at(time, u);
    eval_curve(floats[b][tr], u, v);
    return v[0];
}

void HkxSplineAnim::eval(u32 tr, double time, double t[3], double q[4], double s[3]) const {
    double u;
    const u32 b = block_at(time, u);
    const HkxTrackBlock &tb = blocks[b][tr];
    eval_curve(tb.pos, u, t);
    eval_curve(tb.rot, u, q);
    eval_curve(tb.scl, u, s);
    double len = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    if (len > 1e-12)
        for (int k = 0; k < 4; k++) q[k] /= len;
    else
        q[0] = q[1] = q[2] = 0, q[3] = 1;
}

static bool read_annotations(const HkxPack &pk, u32 obj, HkxSplineAnim &a) {
    const u32 P = pk.ptr_size(), R = pk.refobj_size();
    u32 ann_off = align_up(R + 16 + P, P);
    u32 td, tc;
    if (!pk.array(obj + ann_off, td, tc)) return false;
    const u32 track_size = P + pk.arr_size();  // hkaAnnotationTrack { hkStringPtr trackName; hkArray annotations; }
    const u32 ann_size = 2 * P;                 // hkaAnnotation { hkReal time; hkStringPtr text; } (P aligned)
    for (u32 i = 0; i < tc; i++) {
        u32 tr = td + i * track_size;
        a.annotation_track_names.push_back(pk.str(tr));
        u32 ad, ac;
        if (!pk.array(tr + P, ad, ac)) return false;
        std::vector<HkxAnnotation> v;
        for (u32 j = 0; j < ac; j++) v.push_back({pk.f32_at(ad + j * ann_size), pk.str(ad + j * ann_size + P)});
        a.annotation_tracks.push_back(std::move(v));
    }
    return true;
}

bool hkx_read_animation(const HkxPack &pk, HkxSplineAnim &a, HkxBinding &bind, std::string *err) {
    auto fail = [&](const std::string &m) { if (err) *err = m; return false; };
    const u32 P = pk.ptr_size(), R = pk.refobj_size(), A = pk.arr_size();
    std::vector<u32> anims = pk.of_class("hkaSplineCompressedAnimation");
    if (anims.empty()) {
        std::string classes;
        for (auto &o : pk.objects()) classes += o.second + " ";
        return fail("no hkaSplineCompressedAnimation (classes: " + classes + ")");
    }
    u32 o = anims[0];
    a.duration = pk.f32_at(o + R + 4);
    a.num_tracks = pk.u32_at(o + R + 8);
    a.num_float_tracks = pk.u32_at(o + R + 12);
    const u32 base = R + 16 + P + A;
    a.num_frames = pk.u32_at(o + base);
    a.num_blocks = pk.u32_at(o + base + 4);
    a.max_frames_per_block = pk.u32_at(o + base + 8);
    u32 mask_size = pk.u32_at(o + base + 12);
    a.block_duration = pk.f32_at(o + base + 16);
    a.frame_duration = pk.f32_at(o + base + 24);
    const u32 arrays = align_up(base + 28, P);
    u32 bo_d, bo_c, dd, dc;
    if (!pk.array(o + arrays, bo_d, bo_c) || !pk.array(o + arrays + 4 * A, dd, dc)) return fail("spline: array fixups");
    if (a.num_tracks > 1024 || a.num_blocks == 0 || bo_c != a.num_blocks || a.max_frames_per_block < 2 ||
        a.num_frames == 0 || a.frame_duration <= 0 || !pk.in_range(dd, dc) || !pk.in_range(bo_d, bo_c * 4) ||
        mask_size < a.num_tracks * 4 + a.num_float_tracks)
        return fail("spline: inconsistent header");
    if (!read_annotations(pk, o, a)) return fail("spline: annotation fixups");
    const u8 *data = pk.data().data() + dd;
    a.blocks.resize(a.num_blocks);
    a.floats.assign(a.num_float_tracks ? a.num_blocks : 0, {});
    u32 fo_d, fo_c;  // where each block's float tracks begin, from the block
    bool floats = pk.array(o + arrays + A, fo_d, fo_c) && fo_c == a.num_blocks && pk.in_range(fo_d, fo_c * 4);
    for (u32 b = 0; b < a.num_blocks; b++) {
        Cursor c{data, dc, pk.u32_at(bo_d + b * 4)};
        if (!c.need(mask_size)) return fail("spline: block offset out of range");
        std::vector<HkxTrackBlock> &tbs = a.blocks[b];
        tbs.resize(a.num_tracks);
        for (u32 t = 0; t < a.num_tracks; t++) {
            tbs[t].quant = data[c.p + t * 4 + 0];
            tbs[t].pos_mask = data[c.p + t * 4 + 1];
            tbs[t].rot_mask = data[c.p + t * 4 + 2];
            tbs[t].scl_mask = data[c.p + t * 4 + 3];
        }
        if (a.num_float_tracks && floats) {
            Cursor f{data, dc, c.p + pk.u32_at(fo_d + b * 4)};
            a.floats[b].resize(a.num_float_tracks);
            for (u32 t = 0; t < a.num_float_tracks && floats; t++) floats = read_float(f, data[c.p + a.num_tracks * 4 + t], a.floats[b][t]);
        }
        c.p += mask_size;
        for (u32 t = 0; t < a.num_tracks; t++) {
            HkxTrackBlock &tb = tbs[t];
            int pq = tb.quant & 3, rq = (tb.quant >> 2) & 0xF, sq = (tb.quant >> 6) & 3;
            if (rq < 6) a.rot_quant_hist[rq]++;
            if (pq < 2) a.pos_quant_hist[pq]++;
            if (pq > 1 || sq > 1) return fail("spline: bad vector quantisation");
            if (!read_vector(c, tb.pos_mask, pq, 0.0, tb.pos)) return fail("spline: position track overrun");
            std::string e;
            if (!read_rotation(c, tb.rot_mask, rq, tb.rot, &e)) return fail("spline: rotation track: " + (e.empty() ? "overrun" : e));
            // B-spline blending of q and -q passes near zero; keep adjacent control points in one hemisphere
            // (rotation is unchanged since q and -q are the same rotation).
            for (size_t i = 4; i + 4 <= tb.rot.cps.size(); i += 4) {
                double *q1 = &tb.rot.cps[i], *q0 = &tb.rot.cps[i - 4];
                if (q0[0] * q1[0] + q0[1] * q1[1] + q0[2] * q1[2] + q0[3] * q1[3] < 0) {
                    for (int k = 0; k < 4; k++) q1[k] = -q1[k];
                    a.rot_cp_flips++;
                }
            }
            if (!read_vector(c, tb.scl_mask, sq, 1.0, tb.scl)) return fail("spline: scale track overrun");
        }
    }
    if (!floats) a.floats.clear();
    // Binding (track -> bone)
    std::vector<u32> binds = pk.of_class("hkaAnimationBinding");
    if (!binds.empty()) {
        u32 bo = binds[0];
        bind.skeleton_name = pk.str(bo + R);
        u32 td, tc;
        if (!pk.array(bo + R + 2 * P, td, tc)) return fail("binding: array fixup");
        for (u32 i = 0; i < tc; i++) bind.track_to_bone.push_back((s16)pk.u16_at(td + i * 2));
        if (pk.array(bo + R + 2 * P + A, td, tc))
            for (u32 i = 0; i < tc; i++) bind.float_to_slot.push_back((s16)pk.u16_at(td + i * 2));
        bind.blend_hint = pk.u8_at(bo + R + 2 * P + 2 * A);
        if (!bind.track_to_bone.empty() && bind.track_to_bone.size() != a.num_tracks)
            return fail("binding: track count mismatch");
    }
    return true;
}

}  // namespace oskanim
