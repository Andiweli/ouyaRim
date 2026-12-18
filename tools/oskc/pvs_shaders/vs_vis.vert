#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
layout(push_constant) uniform PC { uint tile_idx; uint words_per_view; } pc;
layout(std430, set = 0, binding = 0) readonly buffer BVerts   { vec4 verts[]; };
layout(std430, set = 0, binding = 1) readonly buffer BSamples { SampleIn samples[]; };
layout(std430, set = 0, binding = 2) readonly buffer BDstVis  { VisVert dst_vis[]; };
layout(location = 0) flat out uint out_word;
layout(location = 1) flat out uint out_mask;
void main() {
    VisVert vv = dst_vis[uint(gl_VertexIndex)];
    vec3 p = verts[vv.vert_idx].xyz;
    uint s = pc.tile_idx / 6u;
    uint f = pc.tile_idx % 6u;
    vec3 q = to_face(f, p - samples[s].eye);
    gl_Position = vec4(q.x, q.y, 4.0 / 0.997, q.z);
    out_word = samples[s].view_idx * pc.words_per_view + (vv.obj_idx >> 5u);
    out_mask = 1u << (vv.obj_idx & 31u);
}
