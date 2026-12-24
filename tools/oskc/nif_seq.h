// The named sequences of a NIF (NiControllerSequence): what each makes its nodes do. Shared by osk-doors and osk-mesh.
#pragma once
#include "matanim.h"
#include "nif.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <map>
#include <string>
#include <strings.h>
#include <vector>

namespace oska {
namespace seq {

inline u32 rd32(const u8 *p) { u32 v; std::memcpy(&v, p, 4); return v; }
inline f32 rdf(const u8 *p) { f32 v; std::memcpy(&v, p, 4); return v; }

typedef std::array<double, 12> M; // row-major 3x4
inline M mul(const M &a, const M &b) {
    M r;
    for (int i = 0; i < 3; i++)
        for (int j = 0; j < 4; j++) {
            r[i * 4 + j] = j == 3 ? a[i * 4 + 3] : 0;
            for (int k = 0; k < 3; k++) r[i * 4 + j] += a[i * 4 + k] * b[k * 4 + j];
        }
    return r;
}
inline M inverse(const M &a) { // rotation and one scale
    const double s2 = a[0] * a[0] + a[4] * a[4] + a[8] * a[8];
    M r;
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) r[i * 4 + j] = a[j * 4 + i] / s2;
        r[i * 4 + 3] = 0;
        for (int k = 0; k < 3; k++) r[i * 4 + 3] -= a[k * 4 + i] / s2 * a[k * 4 + 3];
    }
    return r;
}
inline M wide(const std::array<f32, 12> &a) {
    M r;
    for (int i = 0; i < 12; i++) r[i] = a[i];
    return r;
}
inline void set_quat(M &m, const double q[4]) { // w x y z
    const double w = q[0], x = q[1], y = q[2], z = q[3];
    m[0] = 1 - 2 * (y * y + z * z), m[1] = 2 * (x * y - w * z), m[2] = 2 * (x * z + w * y);
    m[4] = 2 * (x * y + w * z), m[5] = 1 - 2 * (x * x + z * z), m[6] = 2 * (y * z - w * x);
    m[8] = 2 * (x * z - w * y), m[9] = 2 * (y * z + w * x), m[10] = 1 - 2 * (x * x + y * y);
}
inline void get_quat(const M &m, double q[4]) { // x y z w
    const double t = m[0] + m[5] + m[10];
    if (t > 0) {
        const double s = std::sqrt(t + 1) * 2;
        q[3] = s / 4, q[0] = (m[9] - m[6]) / s, q[1] = (m[2] - m[8]) / s, q[2] = (m[4] - m[1]) / s;
        return;
    }
    const int i = m[0] > m[5] && m[0] > m[10] ? 0 : m[5] > m[10] ? 1 : 2, j = (i + 1) % 3, k = (i + 2) % 3;
    const double s = std::sqrt(1 + m[i * 5] - m[j * 5] - m[k * 5]) * 2;
    q[i] = s / 4, q[j] = (m[j * 4 + i] + m[i * 4 + j]) / s, q[k] = (m[k * 4 + i] + m[i * 4 + k]) / s, q[3] = (m[k * 4 + j] - m[j * 4 + k]) / s;
}

// What one node does in a sequence.
struct Track {
    f32 pos[3], rot[4]; // the interpolator's own (w x y z); -FLT_MAX = the node's
    oska::NifShaderAnim move, euler[3];
    std::vector<std::array<f32, 5>> quat; // time, w x y z
    f32 size = -3.4028235e38f;            // its scale: the interpolator's own, -FLT_MAX = the node's
    oska::NifShaderAnim grow;
    double scale_at(f32 t, double own) const {
        f32 v[3] = {size, 0, 0};
        if (grow.key_count) oska::nif_anim_value(grow, t, v);
        return v[0] > -1e30f ? v[0] : own;
    }
    void at(f32 t, M &m) const { // m holds the node's own place
        f32 v[3];
        if (move.key_count) {
            oska::nif_anim_value(move, t, v);
            for (int k = 0; k < 3; k++) m[k * 4 + 3] = v[k];
        } else if (pos[0] > -1e30f)
            for (int k = 0; k < 3; k++) m[k * 4 + 3] = pos[k];
        if (!quat.empty()) {
            size_t i = 0;
            while (i + 1 < quat.size() && quat[i + 1][0] <= t) i++;
            const auto &a = quat[i], &b = quat[std::min(i + 1, quat.size() - 1)];
            const double u = b[0] > a[0] ? std::min(1.0, std::max(0.0, (double)(t - a[0]) / (b[0] - a[0]))) : 0;
            double dot = 0, q[4], n = 0;
            for (int k = 1; k < 5; k++) dot += a[k] * b[k];
            const double sg = dot < 0 ? -1 : 1, th = std::acos(std::min(1.0, std::fabs(dot)));
            for (int k = 0; k < 4; k++) {
                q[k] = th < 1e-4 ? a[k + 1] + (sg * b[k + 1] - a[k + 1]) * u : (std::sin((1 - u) * th) * a[k + 1] + sg * std::sin(u * th) * b[k + 1]) / std::sin(th);
                n += q[k] * q[k];
            }
            for (double &x : q) x /= std::sqrt(n);
            set_quat(m, q);
        } else if (euler[0].key_count || euler[1].key_count || euler[2].key_count) {
            M r = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
            for (int k = 2; k >= 0; k--) { // about x, then y, then z
                f32 e[3];
                oska::nif_anim_value(euler[k], t, e);
                double q[4] = {std::cos(e[0] / 2.), 0, 0, 0};
                q[k + 1] = std::sin(e[0] / 2.);
                M s = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
                set_quat(s, q);
                r = mul(r, s);
            }
            for (int i = 0; i < 3; i++)
                for (int j = 0; j < 3; j++) m[i * 4 + j] = r[i * 4 + j];
        } else if (rot[0] > -1e30f) {
            const double q[4] = {rot[0], rot[1], rot[2], rot[3]};
            set_quat(m, q);
        }
    }
};
struct Sequence {
    f32 start = 0, stop = 0, frequency = 1;
    u32 cycle = 2; // 0 loops, 1 goes back and forth, 2 stops at its end
    std::map<std::string, Track> nodes;
    std::map<std::string, std::vector<std::pair<f32, u8>>> shown; // NiVisController: from when on it is seen (1) or not (0)
    std::map<std::string, bool> shown_at(f32 t) const {
        std::map<std::string, bool> r;
        for (const auto &v : shown) {
            u8 on = v.second.front().second;
            for (const auto &k : v.second)
                if (k.first <= t) on = k.second;
            r[v.first] = on != 0;
        }
        return r;
    }
    std::vector<std::pair<f32, std::string>> text; // NiTextKeyExtraData
};

struct File {
    const std::vector<u8> d;
    const oska::NifFile &nif;
    const u8 *block(s32 b) const { return d.data() + nif.blocks.offs[(size_t)b]; }
    const u8 *end(s32 b) const { return block(b) + nif.blocks.sizes[(size_t)b]; }
    std::string str(u32 i) const { return i < nif.blocks.strings.size() ? nif.blocks.strings[i] : std::string(); }

    static bool keys(const u8 *&p, const u8 *e, u32 ncomp, oska::NifShaderAnim &a) {
        if (e - p < 4) return false;
        a.ncomp = ncomp;
        const u32 n = rd32(p);
        p += 4;
        if (!n) return true;
        a.key_type = rd32(p);
        p += 4;
        a.key_count = n;
        if ((size_t)(e - p) < (size_t)n * a.key_floats() * 4) return false;
        for (u32 i = 0; i < n * a.key_floats(); i++, p += 4) a.keys.push_back(rdf(p));
        return true;
    }
    bool track(s32 ip, Track &t, std::string &why) const {
        if (!nif.blocks.valid(ip)) return false;
        if (nif.blocks.type(ip) != "NiTransformInterpolator") { why = nif.blocks.type(ip); return false; }
        const u8 *p = block(ip);
        for (int k = 0; k < 3; k++) t.pos[k] = rdf(p + k * 4);
        for (int k = 0; k < 4; k++) t.rot[k] = rdf(p + 12 + k * 4);
        t.size = rdf(p + 28);
        const s32 dt = (s32)rd32(p + 32);
        if (!nif.blocks.valid(dt)) return true;
        if (nif.blocks.type(dt) != "NiTransformData") { why = nif.blocks.type(dt); return false; }
        const u8 *e = end(dt);
        p = block(dt);
        const u32 n = rd32(p);
        p += 4;
        if (n) {
            const u32 kind = rd32(p);
            p += 4;
            if (kind == 4) {
                for (oska::NifShaderAnim &a : t.euler)
                    if (!keys(p, e, 1, a)) { why = "short"; return false; }
            } else {
                const size_t sz = kind == 3 ? 32 : 20;
                if ((size_t)(e - p) < n * sz) { why = "short"; return false; }
                for (u32 i = 0; i < n; i++, p += sz) t.quat.push_back({rdf(p), rdf(p + 4), rdf(p + 8), rdf(p + 12), rdf(p + 16)});
            }
        }
        if (!keys(p, e, 3, t.move) || !keys(p, e, 1, t.grow)) { why = "short"; return false; }
        return true;
    }
    // A NiBoolInterpolator's keys (its value, when it has none: at 0).
    std::vector<std::pair<f32, u8>> bools(s32 ip) const {
        std::vector<std::pair<f32, u8>> r;
        if (!nif.blocks.valid(ip) || nif.blocks.type(ip) != "NiBoolInterpolator" || nif.blocks.sizes[(size_t)ip] < 5) return r;
        const s32 dt = (s32)rd32(block(ip) + 1);
        if (nif.blocks.valid(dt) && nif.blocks.type(dt) == "NiBoolData" && nif.blocks.sizes[(size_t)dt] >= 4) {
            const u8 *p = block(dt);
            const u32 n = rd32(p);
            p += 8;
            for (u32 i = 0; i < n && p + 5 <= end(dt); i++, p += 5) r.emplace_back(rdf(p), p[4]);
        }
        if (r.empty() && block(ip)[0] < 2) r.emplace_back(0.f, block(ip)[0]);
        return r;
    }
    // Whether block b is a NiControllerSequence whose fields are all there.
    bool is_sequence(size_t b) const {
        if (nif.blocks.type((s32)b) != "NiControllerSequence" || nif.blocks.sizes[b] < 12 + 24) return false;
        return rd32(block((s32)b) + 4) <= (nif.blocks.sizes[b] - (12 + 24)) / 29;
    }
    std::string sequence_name(size_t b) const { return str(rd32(block((s32)b))); }
    // The sequence of block b. `why`: what kept a node's track from being read (its type), if anything.
    void read_sequence(size_t b, Sequence &q, std::string &why) const {
        const u8 *p = block((s32)b);
        const u32 n = rd32(p + 4);
        p += 12;
        for (u32 i = 0; i < n; i++, p += 29) {
            if (str(rd32(p + 17)) == "NiVisController") {
                auto v = bools((s32)rd32(p));
                if (!v.empty()) q.shown.emplace(str(rd32(p + 9)), std::move(v));
                continue;
            }
            if (str(rd32(p + 17)) != "NiTransformController") continue;
            Track t;
            if (track((s32)rd32(p), t, why)) q.nodes.emplace(str(rd32(p + 9)), t);
        }
        q.cycle = rd32(p + 8), q.frequency = rdf(p + 12);
        q.start = rdf(p + 16), q.stop = rdf(p + 20);
        if (const s32 tk = (s32)rd32(p + 4); nif.blocks.valid(tk) && nif.blocks.type(tk) == "NiTextKeyExtraData" && nif.blocks.sizes[(size_t)tk] >= 8) {
            const u8 *k = block(tk) + 4;
            const u32 m = rd32(k);
            k += 4;
            for (u32 i = 0; i < m && k + 8 <= end(tk); i++, k += 8) q.text.emplace_back(rdf(k), str(rd32(k + 4)));
        }
    }
    bool sequence(const char *name, Sequence &q, std::string &why) const {
        for (size_t b = 0; b < nif.blocks.type_of.size(); b++) {
            if (!is_sequence(b) || (name && strcasecmp(sequence_name(b).c_str(), name))) continue; // none named: the first
            read_sequence(b, q, why);
            return true;
        }
        return false;
    }
    // What is seen and what is not as these begin; the first that says so counts.
    std::map<std::string, bool> shown_in(const std::vector<std::string> &clips) const {
        std::map<std::string, bool> r;
        for (const std::string &c : clips) {
            Sequence q;
            std::string why;
            if (!sequence(c.c_str(), q, why)) continue;
            const auto at = q.shown_at(q.start);
            r.insert(at.begin(), at.end());
        }
        return r;
    }
};

// Where the nodes of a sequence stand in their parents at time t. `rest`: all nodes of the file (NifFile::node_local).
inline std::map<std::string, std::array<f32, 12>> pose_at(const Sequence &q, f32 t, const std::map<std::string, std::array<f32, 12>> &rest) {
    std::map<std::string, std::array<f32, 12>> r;
    for (const auto &n : q.nodes) {
        const auto it = rest.find(n.first);
        if (it == rest.end()) continue;
        M l = wide(it->second);
        const double s = std::sqrt(l[0] * l[0] + l[4] * l[4] + l[8] * l[8]);
        n.second.at(t, l);
        const double s2 = std::sqrt(l[0] * l[0] + l[4] * l[4] + l[8] * l[8]);
        for (int i = 0; i < 12; i++) r[n.first][(size_t)i] = (f32)(l[(size_t)i] * (i % 4 == 3 || s2 < 1e-9 ? 1 : s / s2));
    }
    return r;
}

} // namespace seq
} // namespace oska
