// T-CHARS2 [v1.8]: derived skin subsurface + specular texture (osk/mesh.h "[v1.8] skin subsurface / specular").
// rgb = the _sk SubSurface map (texture set slot 2), a = the _s specular map's red (slot 7). Built by osk-tex for the
// texture path "<sk>|<s>" as an uncompressed RGBA8 DDS that convert_dds then swizzles and mip-maps.
#pragma once

#include <osk/types.h>

#include <string>
#include <vector>

namespace oska {

// Decodes level 0 of a DDS (BC1/BC2/BC3/RGBA8) to row-major RGBA8 (R in byte 0).
bool dds_decode_rgba(const u8 *data, size_t size, u32 &w, u32 &h, std::vector<u8> &rgba, std::string &err);

// Box-resamples (down) or replicates (up) an RGBA8 image to w x h.
std::vector<u8> rgba_resize(const std::vector<u8> &src, u32 sw, u32 sh, u32 w, u32 h);

// Composes the derived texture from the two source DDS files (either may be null/empty) and writes it as an
// uncompressed 32-bit DDS (no mips). Level 0 = the larger source size, capped at max_dim (power of two).
bool build_subspec_dds(const u8 *sk, size_t sk_size, const u8 *s, size_t s_size, u32 max_dim, std::vector<u8> &dds,
                       std::string &err);

// issue #4: weapon blood. Skyrim's effect shader (BLOOD) reads textures/blood/bloodedge01.dds as masks, not colour:
// green = where (alpha test), blue = how much blood (thinned near the edge of the green), and the colour
// saturate((2,1,1) - blood) * (1 - blood * REF_Z) multiplies the weapon (REF = the engine's AlphaTestRef for blood).
// Built by osk-tex for "<source>|blood" as an uncompressed RGBA8 DDS (level 0 size) to draw alpha-blended (the mesh
// builder gives weapon-blood materials SRC_ALPHA / INV_SRC_ALPHA, so the draw's alpha fades it); drawn as it is
// stored, it was a rainbow. kBloodUnder: the weapon brightness the multiply is matched at.
constexpr f32 kBloodRefX = 0.f, kBloodRefY = 0.2f, kBloodRefZ = 0.5f, kBloodUnder = 0.45f;
inline const char *weapon_blood_suffix() { return "|blood"; }
bool build_weapon_blood_dds(const u8 *src, size_t size, std::vector<u8> &dds, std::string &err);

// Multi-layer parallax on somebody who moves (shader type 11: the frost atronach): Skyrim looks through the outer layer,
// colour = mix(outer, inner at uv * scale, facing * (1 - outer.a)), and adds the environment. Our skinned shader draws
// one layer, so both go into one texture, "<outer>|layers|<inner>|<scale u> <scale v> <env scale>|<cube>": the facing at its
// mean over a round body (kLayerFacing), the environment as the cube's mean colour.
constexpr f32 kLayerFacing = 2.f / 3.f;
// The same of what stands still (ice walls, glaciers, windows: "..|<cube>|<normal map>"): the engine finds it by the pair of outer
// texture and normal map (mesh.h osk_layers_key), so no model has to know of it.
struct Layered { std::string outer, inner, cube; f32 su = 1.f, sv = 1.f, env = 0.f; std::string normal = {}; };
std::string layered_path(const Layered &l);
bool layered_parse(const std::string &path, Layered &l);
bool build_layered_dds(const Layered &l, const std::vector<u8> &outer, const std::vector<u8> &inner, const std::vector<u8> &cube,
                       const std::vector<u8> &normal, std::vector<u8> &dds, std::string &err);

// The lichen of Falmer caves as it glows (MATO's model test/falmerdirectionalglow.nif): "<texture>|glows|<emissive multiple>
// <alpha test>": rgb = colour * multiple where the test passes, black elsewhere, to be added.
struct Glowing { std::string base; f32 mult = 1.f, ref = 0.f; };
std::string glowing_path(const Glowing &g);
bool glowing_parse(const std::string &path, Glowing &g);
bool build_glowing_dds(const Glowing &g, const std::vector<u8> &base, std::vector<u8> &dds, std::string &err);

}  // namespace oska
