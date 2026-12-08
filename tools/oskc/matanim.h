// T-FXANIM: NIF shader-property controllers -> OSKM v1.7 material animation tracks (osk/mesh.h OskMatAnimTable).
// Maps each parsed controller (NifShaderAnim) to an OSK_MATANIM_* target and resamples its keys into a
// piecewise-linear table of at most OSK_MATANIM_MAX_KEYS keys.
#pragma once

#include "nif.h"

#include <osk/mesh.h>

#include <map>
#include <string>
#include <vector>

namespace oska {

struct MatAnimTrack {
    OskMatAnimTrack t{};               // key_first is filled by the writer
    std::vector<OskMatAnimKey> keys;
    bool operator==(const MatAnimTrack &o) const;
};

struct MatAnimStats {
    u32 controllers = 0;      // controllers seen on converted materials
    u32 tracks = 0;           // tracks written
    u32 keys = 0;             // keys written
    u32 resampled = 0;        // tracks whose curve was resampled (quadratic / TBC / degrees -> cosine)
    u32 tolerance_raised = 0; // tracks that needed a coarser tolerance to fit OSK_MATANIM_MAX_KEYS
    u32 dropped = 0;          // controllers not converted (see dropped_why)
    std::map<std::string, u32> dropped_why;
    std::map<std::string, u32> targets;  // tracks per target name
    void add(const MatAnimStats &o);
};

const char *matanim_target_name(u32 target);

// Target for a controller (source + controlled variable), or -1 when unsupported.
int matanim_target(const NifShaderAnim &a);

// Value of a parsed NIF curve at time t (seconds, NIF key time domain): linear / quadratic (cubic Hermite with the left
// key's out tangent and the right key's in tangent over the normalised segment) / TBC (Kochanek-Bartels tangents) /
// constant (step) keys; clamps outside the key range. ncomp values written to out.
void nif_anim_value(const NifShaderAnim &a, f32 t, f32 out[3]);

// Piecewise-linear resampling of a curve (optionally through `xf`, e.g. degrees -> cosine) to within `tol` of the
// curve at segment midpoints, at most max_keys keys. Returns false when the controller has no usable keys/value.
bool sample_shader_anim(const NifShaderAnim &a, bool deg_to_cos, f32 tol, u32 max_keys, std::vector<OskMatAnimKey> &out,
                        bool *resampled = nullptr, bool *tol_raised = nullptr);

// Tracks of one material (rest = the material built from m). `flags_out` may gain OSK_MAT_GLOW for lit materials whose
// emissive is animated (rest multiple 0 would otherwise switch emission off for good).
std::vector<MatAnimTrack> build_matanim_tracks(const NifMaterial &m, const OskMaterial &rest, u32 &flags_out,
                                               MatAnimStats &st);

// Serialises the OSKM v1.6 table for materials[i] -> tracks (only materials with tracks). Empty when none.
std::vector<u8> write_matanim_table(const std::vector<std::vector<MatAnimTrack>> &per_material);

// Validates a v1.6 table inside an OSKM payload; empty string when valid.
std::string validate_matanim(const u8 *p, size_t n);

}  // namespace oska
