#version 450
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
layout(push_constant) uniform PC { uint tile_idx; uint words_per_view; } pc;
layout(std430, set = 0, binding = 0) readonly buffer BVerts   { vec4 verts[]; };
layout(std430, set = 0, binding = 1) readonly buffer BSamples { SampleIn samples[]; };
void main() {
    vec3 p = verts[uint(gl_VertexIndex)].xyz;
    uint s = pc.tile_idx / 6u;
    uint f = pc.tile_idx % 6u;
    vec3 q = to_face(f, p - samples[s].eye);
    gl_Position = vec4(q.x, q.y, 4.0, q.z);
}
