struct GpuCluster {
    vec3 bmin; uint idx_first;
    vec3 bmax; uint idx_count;
    vec3 center; float radius;
    vec3 cone_apex; float cone_cutoff;
    vec3 cone_axis; uint obj_idx;
    uint kind; // 0 = occ, 2 = rest
    uint pad0, pad1, pad2;
};

struct GpuObj {
    vec3 bmin; float radius;
    vec3 bmax; float fade;
    vec3 center; int bit;
    int cx, cy;
    uint flags; // bit 0: occluder, bit 1: lod
    uint cl_first;
    uint cl_count;
    uint pad0, pad1, pad2;
};

struct SampleIn {
    vec3 eye;
    uint view_idx;
};

struct DrawIndirect {
    uint vertexCount;
    uint instanceCount;
    uint firstVertex;
    uint firstInstance;
};

struct DrawIndexedIndirect {
    uint indexCount;
    uint instanceCount;
    uint firstIndex;
    int  vertexOffset;
    uint firstInstance;
};

struct WorkItem {
    uint tile;
    uint cid;
    uint dst_off;
    uint obj_idx;
};

struct VisVert {
    uint vert_idx;
    uint obj_idx;
};

struct CandItem {
    uint sample_idx;
    uint id;
    uint face_mask;
    uint pad;
};

vec3 to_face(uint f, vec3 d) {
    if (f == 0u) return vec3(d.y, d.z, d.x);
    if (f == 1u) return vec3(-d.y, d.z, -d.x);
    if (f == 2u) return vec3(-d.x, d.z, d.y);
    if (f == 3u) return vec3(d.x, d.z, -d.y);
    if (f == 4u) return vec3(d.x, d.y, d.z);
    return vec3(d.x, -d.y, -d.z);
}

bool surely_loaded(float cam, int cell) {
    float f = cam * (1.0 / 4096.0);
    int c = int(floor(f));
    float fr = f - float(c);
    int d = cell - c;
    if (d == 0) return true;
    if (d == 1) return fr >= 0.25;
    if (d == -1) return fr <= 0.75;
    return false;
}

uint sphere_faces(vec3 c, float r, vec3 eye) {
    vec3 d = c - eye;
    uint m = 0u;
    float k = 1.41421357 * r;
    for (uint f = 0u; f < 6u; f++) {
        vec3 q = to_face(f, d);
        if (q.z > -r && q.z + k >= abs(q.x) && q.z + k >= abs(q.y)) m |= (1u << f);
    }
    return m;
}
