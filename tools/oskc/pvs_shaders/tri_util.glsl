// Can a triangle leave a mark on its face? `no` only when that is sure: beside the face, between the pixels' middles, turned away
// (with `one_sided`) or, with `hiz`, behind all that is drawn there. e: twice the rounding of a
// rasterizer's coordinates (Vulkan asks for 1/16 pixel, and Apple's GPUs have no more).
bool tri_counts(vec3 a, vec3 b, vec3 c, uint f, uint s, bool one_sided, bool hiz, float z_scale) {
    vec3 q0 = to_face(f, a), q1 = to_face(f, b), q2 = to_face(f, c);
    float min_z = min(q0.z, min(q1.z, q2.z));
    if (min_z <= 4.1) return max(q0.z, max(q1.z, q2.z)) > 3.9; // (the near plane is at 4, and walls stand exactly there)
    const float e = 1.0 / 8.0;
    float hn = float(pc.res) * 0.5;
    vec2 p0 = (q0.xy / q0.z + 1.0) * hn, p1 = (q1.xy / q1.z + 1.0) * hn, p2 = (q2.xy / q2.z + 1.0) * hn;
    vec2 lo = min(p0, min(p1, p2)) - e, hi = max(p0, max(p1, p2)) + e;
    vec2 first = max(ceil(lo - 0.5), vec2(0.0)), last = min(floor(hi - 0.5), vec2(float(pc.res) - 1.0));
    if (first.x > last.x || first.y > last.y) return false;
    if (one_sided) {
        vec2 u = p1 - p0, v = p2 - p0;
        if (u.x * v.y - v.x * u.y > 0.25 * (hi.x - lo.x + hi.y - lo.y)) return false;
    }
    return !hiz || rect_visible(ivec4(first, last), z_scale / min_z, f, s, pc.res);
}
