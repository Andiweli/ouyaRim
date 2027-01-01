// May something at depth test_z be seen in the pixels r = (x0, y0, x1, y1) of a face?
bool rect_visible(ivec4 r, float test_z, uint f, uint s_local, uint res) {
    int x0 = r.x, y0 = r.y, x1 = r.z, y1 = r.w;
    int ox = int(f * res);
    int oy = int(s_local * res);
    int w = x1 - x0 + 1;
    int h = y1 - y0 + 1;

    if (w > 12 || h > 12) {
        int hx0 = (ox + x0) >> 4, hx1 = (ox + x1) >> 4;
        int hy0 = (oy + y0) >> 4, hy1 = (oy + y1) >> 4;
        for (int hy = hy0; hy <= hy1; hy++)
            for (int hx = hx0; hx <= hx1; hx++)
                if (test_z >= imageLoad(hiz16, ivec2(hx, hy)).x) return true;
        return false;
    } else if (w > 3 || h > 3) {
        int hx0 = (ox + x0) >> 2, hx1 = (ox + x1) >> 2;
        int hy0 = (oy + y0) >> 2, hy1 = (oy + y1) >> 2;
        for (int hy = hy0; hy <= hy1; hy++)
            for (int hx = hx0; hx <= hx1; hx++)
                if (test_z >= imageLoad(hiz4, ivec2(hx, hy)).x) return true;
        return false;
    } else {
        for (int py = y0; py <= y1; py++)
            for (int px = x0; px <= x1; px++)
                if (test_z >= texelFetch(depthTex, ivec2(ox + px, oy + py), 0).x) return true;
        return false;
    }
}

bool aabb_visible_face(vec3 bmin, vec3 bmax, vec3 eye, uint f, uint s_local, uint res, float z_scale) {
    float min_z = 1e30, max_z = -1e30;
    float min_nx = 1e30, max_nx = -1e30;
    float min_ny = 1e30, max_ny = -1e30;
    bool any_near = false;
    for (uint i = 0u; i < 8u; i++) {
        vec3 p = vec3((i & 1u) != 0u ? bmax.x : bmin.x,
                      (i & 2u) != 0u ? bmax.y : bmin.y,
                      (i & 4u) != 0u ? bmax.z : bmin.z);
        vec3 q = to_face(f, p - eye);
        min_z = min(min_z, q.z);
        max_z = max(max_z, q.z);
        if (q.z > 4.0) {
            float iw = 1.0 / q.z;
            min_nx = min(min_nx, q.x * iw);
            max_nx = max(max_nx, q.x * iw);
            min_ny = min(min_ny, q.y * iw);
            max_ny = max(max_ny, q.y * iw);
        } else {
            any_near = true;
        }
    }
    if (max_z <= 4.0) return false;
    if (any_near) return true;
    if (max_nx < -1.0 || min_nx > 1.0 || max_ny < -1.0 || min_ny > 1.0) return false;

    float test_z = z_scale / min_z;
    float hn = float(res) * 0.5;
    int x0 = max(0, int(floor((min_nx + 1.0) * hn)) - 1);
    int x1 = min(int(res) - 1, int(ceil((max_nx + 1.0) * hn)) + 1);
    int y0 = max(0, int(floor((min_ny + 1.0) * hn)) - 1);
    int y1 = min(int(res) - 1, int(ceil((max_ny + 1.0) * hn)) + 1);
    if (x0 > x1 || y0 > y1) return false;

    return rect_visible(ivec4(x0, y0, x1, y1), test_z, f, s_local, res);
}

bool sphere_visible_exact(vec3 c, float r, vec3 eye, uint s_local, uint res) {
    vec3 d = c - eye;
    if (length(d) <= r * 1.5 + 8.0) return true;
    uint m = sphere_faces(c, r, eye);
    float hn = float(res) * 0.5;
    for (uint f = 0u; f < 6u; f++) {
        if (((m >> f) & 1u) == 0u) continue;
        vec3 q = to_face(f, d);
        float wn = q.z - r, wf = q.z + r;
        if (wn < 8.0) return true;
        float test_z = 4.0 / wn;
        float lox = (q.x - r < 0.0) ? (q.x - r) / wn : (q.x - r) / wf;
        float hix = (q.x + r > 0.0) ? (q.x + r) / wn : (q.x + r) / wf;
        float loy = (q.y - r < 0.0) ? (q.y - r) / wn : (q.y - r) / wf;
        float hiy = (q.y + r > 0.0) ? (q.y + r) / wn : (q.y + r) / wf;
        int x0 = int(max(0.0, (lox + 1.0) * hn - 1.0));
        int x1 = int(min(float(res) - 1.0, (hix + 1.0) * hn + 1.0));
        int y0 = int(max(0.0, (loy + 1.0) * hn - 1.0));
        int y1 = int(min(float(res) - 1.0, (hiy + 1.0) * hn + 1.0));
        int ox = int(f * res), oy = int(s_local * res);
        bool pass4 = false;
        for (int hy = (oy + y0) >> 2; hy <= ((oy + y1) >> 2) && !pass4; hy++)
            for (int hx = (ox + x0) >> 2; hx <= ((ox + x1) >> 2); hx++)
                if (test_z >= imageLoad(hiz4, ivec2(hx, hy)).x) { pass4 = true; break; }
        if (!pass4) continue;
        for (int ty = y0; ty <= y1; ty++)
            for (int tx = x0; tx <= x1; tx++)
                if (test_z >= texelFetch(depthTex, ivec2(ox + tx, oy + ty), 0).x) return true;
    }
    return false;
}
