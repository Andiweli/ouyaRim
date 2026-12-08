// FaceGen TRI ("FRTRI003") reader (T-CHARGEN). Skyrim head parts carry up to three .tri files (HDPT NAM0/NAM1):
// race morphs ("<part>races.tri": one morph per race, e.g. "NordRace"), expressions/phonemes ("<part>.tri") and
// character-creation morphs ("<part>chargen.tri": NoseLong, JawWide, NoseType1..30, ...).
// Layout (little endian): magic[8], 14 x s32 header {vertices, triangles, quads, labelled vertices, labelled surface
// points, uv count, flags (1 = uv block), morphs, modifiers, modifier vertices, 4 x reserved}; f32 vertices
// [(vertices + modifier vertices) * 3]; s32 triangles [3n]; s32 quads [4n]; if flags & 1: f32 uv [2 * uv count] +
// s32 uv triangles [3n]; morphs: {s32 name length incl. NUL, name, f32 scale, s16 delta[vertices * 3]};
// modifiers: {s32 name length, name, s32 count, s32 vertex index[count]} (positions = the modifier vertices in order).
#pragma once

#include <osk/types.h>

#include <string>
#include <vector>

namespace oska {

struct TriMorph {
    std::string name;
    float scale = 0;
    std::vector<s16> delta;  // vertices * 3; position += delta * scale
};

struct TriModifier {
    std::string name;
    std::vector<u32> index;
    std::vector<float> pos;  // index.size() * 3 absolute positions
};

struct TriFile {
    u32 vertex_count = 0, triangle_count = 0;
    std::vector<float> pos;  // vertex_count * 3
    std::vector<float> uv;   // uv_count * 2 (may differ from the vertex count)
    std::vector<u32> uv_tris;
    std::vector<u32> tris;
    std::vector<TriMorph> morphs;
    std::vector<TriModifier> modifiers;
};

bool tri_parse(const u8 *data, size_t size, TriFile &out, std::string &err);

}  // namespace oska
