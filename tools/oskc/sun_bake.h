// Shade that does not move: which surfaces the sun never reaches. A ray test against triangles (mesh or placed meshes),
// shared by osk-mesh --sun-split (one model's own walls and roof) and osk-sunshade (what stands inside other models).
// Skyrim has sun shadow maps; this engine has none, so without this every room built outdoors (towers, ruins, porches,
// tents) is lit by the sun through its walls.
#pragma once

#include <osk/types.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace sunb {

struct P3 { float v[3]; };
struct Tri3 { P3 p[3]; };

// Any-hit BVH over triangles (median split, 4 per leaf).
class Bvh {
public:
    void build(std::vector<Tri3> tris) {
        t_ = std::move(tris);
        nodes_.clear();
        if (t_.empty()) return;
        nodes_.reserve(t_.size());
        split(0, (u32)t_.size());
    }
    bool empty() const { return t_.empty(); }
    const float *lo() const { return nodes_[0].lo; }
    const float *hi() const { return nodes_[0].hi; }
    bool hit(const float o[3], const float d[3], float tmax, float tmin = 1e-3f) const {
        if (t_.empty()) return false;
        float inv[3];
        for (int k = 0; k < 3; k++) inv[k] = 1.f / (std::fabs(d[k]) > 1e-12f ? d[k] : (d[k] < 0 ? -1e-12f : 1e-12f));
        u32 st[64];
        int n = 0;
        st[n++] = 0;
        while (n) {
            const Node &x = nodes_[st[--n]];
            if (!box(x, o, inv, tmax)) continue;
            if (x.count) {
                for (u32 i = 0; i < x.count; i++)
                    if (tri(t_[x.first + i], o, d, tmax, tmin)) return true;
            } else if (n < 62) {
                st[n++] = x.first;
                st[n++] = x.right;
            }
        }
        return false;
    }

private:
    struct Node { float lo[3], hi[3]; u32 first, right, count; };
    std::vector<Tri3> t_;
    std::vector<Node> nodes_;
    static bool box(const Node &x, const float o[3], const float inv[3], float tmax) {
        float a = 0.f, b = tmax;
        for (int k = 0; k < 3; k++) {
            float p = (x.lo[k] - o[k]) * inv[k], q = (x.hi[k] - o[k]) * inv[k];
            if (p > q) std::swap(p, q);
            a = std::max(a, p), b = std::min(b, q);
        }
        return a <= b;
    }
    static bool tri(const Tri3 &t, const float o[3], const float d[3], float tmax, float tmin) {
        float e1[3], e2[3], s[3], q[3], h[3];
        for (int k = 0; k < 3; k++) e1[k] = t.p[1].v[k] - t.p[0].v[k], e2[k] = t.p[2].v[k] - t.p[0].v[k], s[k] = o[k] - t.p[0].v[k];
        cross(d, e2, h);
        float a = dot(e1, h);
        if (std::fabs(a) < 1e-9f) return false;
        float f = 1.f / a, u = f * dot(s, h);
        if (u < 0.f || u > 1.f) return false;
        cross(s, e1, q);
        float v = f * dot(d, q);
        if (v < 0.f || u + v > 1.f) return false;
        float w = f * dot(e2, q);
        return w > tmin && w < tmax;
    }
    u32 split(u32 b, u32 e) {
        u32 id = (u32)nodes_.size();
        nodes_.push_back({});
        Node x{};
        for (int k = 0; k < 3; k++) x.lo[k] = 1e30f, x.hi[k] = -1e30f;
        for (u32 i = b; i < e; i++)
            for (const P3 &p : t_[i].p)
                for (int k = 0; k < 3; k++) x.lo[k] = std::min(x.lo[k], p.v[k]), x.hi[k] = std::max(x.hi[k], p.v[k]);
        if (e - b <= 4) {
            x.first = b, x.count = e - b;
            nodes_[id] = x;
            return id;
        }
        int ax = 0;
        for (int k = 1; k < 3; k++)
            if (x.hi[k] - x.lo[k] > x.hi[ax] - x.lo[ax]) ax = k;
        u32 m = (b + e) / 2;
        std::nth_element(t_.begin() + b, t_.begin() + m, t_.begin() + e, [&](const Tri3 &p, const Tri3 &q) {
            return p.p[0].v[ax] + p.p[1].v[ax] + p.p[2].v[ax] < q.p[0].v[ax] + q.p[1].v[ax] + q.p[2].v[ax];
        });
        x.first = split(b, m);
        x.right = split(m, e);
        x.count = 0;
        nodes_[id] = x;
        return id;
    }

public:
    static float dot(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
    static void cross(const float *a, const float *b, float *o) {
        o[0] = a[1] * b[2] - a[2] * b[1], o[1] = a[2] * b[0] - a[0] * b[2], o[2] = a[0] * b[1] - a[1] * b[0];
    }
};

// Unit normal (of the winding) and area; 0 for a degenerate triangle.
inline float face(const Tri3 &t, float n[3]) {
    float a[3], b[3];
    for (int k = 0; k < 3; k++) a[k] = t.p[1].v[k] - t.p[0].v[k], b[k] = t.p[2].v[k] - t.p[0].v[k];
    Bvh::cross(a, b, n);
    float l = std::sqrt(Bvh::dot(n, n));
    if (l < 1e-9f) return 0.f;
    for (int k = 0; k < 3; k++) n[k] /= l;
    return l * 0.5f;
}

}  // namespace sunb
