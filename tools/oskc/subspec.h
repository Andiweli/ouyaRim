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

}  // namespace oska
