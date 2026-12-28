// OSKS / OSKA payload builders + validation (osk-anim). See docs/anim/anim_format.h.
#pragma once

#include "anim_format_inc.h"
#include "hkx.h"
#include "hkx_bsa.h"

#include <array>
#include <map>
#include <string>
#include <vector>

namespace oskanim {

struct AnimBuildOptions {
    double rot_static_deg = 0.01;    // channel is static if every key is within this of key 0
    double trans_static = 0.002;     // units
    double scale_static = 1e-4;
    bool keep_names = true;
    int error_subsamples = 4;        // error evaluation points per frame interval
    bool mirrored = false;           // turned about left and right (hkbClipGenerator's mirror flag)
    std::vector<int> mirror_pairs;   // which bone is across from each (empty: by name)
    bool adaptive_rate = true;       // try 10/15/20 Hz keys and keep the lowest rate within tolerance
    double rate_rot_tol_deg = 0.5;   // body-bone local rotation tolerance for a reduced key rate
    double rate_model_tol = 0.25;    // body-bone model-space position tolerance (units, 1 unit ~ 1.4 cm)
    std::map<std::string, std::array<f32, 3>> lags; // appended bones that trail: move, turn, most (OskSkelLag)
    u32 extends_clip_bones = 0;      // T-CHARS4: OSKS with OSK_SKEL_F_EXTENDS (bones [0, n) = a base skeleton's)
};

struct AnimStats {
    u32 tracks = 0, frames = 0;   // frames = output keys
    u32 src_frames = 0;           // source (Havok) frames
    f32 duration = 0, fps = 0;
    u32 rot_dyn = 0, rot_static = 0, rot_bind = 0;        // channel classification
    u32 trans_dyn = 0, trans_static = 0, trans_bind = 0;
    u32 scale_dyn = 0, scale_static = 0, scale_bind = 0;
    u32 events = 0;
    double max_rot_err_deg = 0;   // local rotation, runtime sampling vs spline evaluation
    u32 worst_rot_track = 0;
    double worst_rot_time = 0;
    double max_trans_err = 0;     // local translation (units)
    double max_model_err = 0;     // model-space bone position (units), over all bones and sample times
    double body_rot_err_deg = 0;  // same, restricted to body bones (anim_is_aux_bone() == false)
    double body_model_err = 0;
    double max_nonuniform_scale = 0;
    u32 sanitized_keys = 0;       // source keys with non-finite / absurd values replaced by the nearest sane key
    u32 out_bytes = 0;
    u32 behavior_events = 0;      // events added from animationdata clip triggers
    u32 root_keys = 0;
};

// Behaviour-side data merged into a clip (from animationdatasinglefile.txt, see anim_motion.h).
struct AnimExtras {
    std::vector<OskAnimRootKey> root;                 // empty = no root motion
    std::vector<std::pair<f32, std::string>> events;  // (time, text)
};

// Weapon / anim-object / camera / x_ helper bones: they snap between frames in Skyrim clips (attachment
// switches), so their sub-frame error is reported separately from the body.
bool anim_is_aux_bone(const std::string &name);

// The bone across the middle of each, itself in the middle.
std::vector<int> anim_mirror_bones(const HkxSkeleton &sk);

// Picks the main skeleton of a skeleton.hkx (largest bone count, ragdoll skeletons skipped).
const HkxSkeleton *anim_pick_skeleton(const std::vector<HkxSkeleton> &sks);

std::vector<u8> anim_build_osks(const HkxSkeleton &sk, const AnimBuildOptions &opt);
// Returns empty and sets *err on failure.
std::vector<u8> anim_build_oska(const HkxSkeleton &sk, u64 skeleton_key, const HkxSplineAnim &a, const HkxBinding &b,
                                const AnimBuildOptions &opt, AnimStats *st, std::string *err,
                                const AnimExtras *extra = nullptr);

// Reference sampler for an OSKA payload (desktop emulation of the runtime; double precision).
// Writes local transforms into the pose arrays (size skeleton bone count; untouched entries unchanged).
struct RefPose {
    std::vector<double> q, t, s;  // q: 4*n, t: 3*n, s: n
    void init(const HkxSkeleton &sk);
};
bool anim_ref_sample(const u8 *payload, size_t size, double time, RefPose &pose);
// Model-space positions from a local pose.
void anim_ref_model_positions(const HkxSkeleton &sk, const RefPose &p, std::vector<double> &pos3);

// T-CHARS4: appends the NIF skeleton nodes whose name starts with `prefix` (case-insensitive) and that `sk` lacks
// (beast tails: skeletonbeast.nif TailBone01..05 on the human skeleton.hkx), parented by NIF parent name, with their
// NIF bind transform made local. world / parent: NifFile::node_world_by_name / node_parent_by_name. *shared_rot_deg /
// *shared_trans: largest difference between the NIF and HKX local bind of the bones both have (consistency check).
// Returns the number of bones added, -1 (and *err) when a node's parent chain never reaches the skeleton.
int anim_extend_skeleton(HkxSkeleton &sk, const std::map<std::string, std::array<f32, 12>> &world,
                         const std::map<std::string, std::string> &parent, const std::string &prefix,
                         double *shared_rot_deg, double *shared_trans, std::string *err);
int anim_extend_skeleton(HkxSkeleton &sk, const std::map<std::string, std::array<f32, 12>> &world,
                         const std::map<std::string, std::string> &parent, std::vector<std::string> todo,
                         double *shared_rot_deg, double *shared_trans, std::string *err); // these nodes

// Converter line lists. which = "sets": the lines the shared set table (osk/anim_sets.h) needs (skeleton, extend,
// project, anim); "all": the default list (human / wolf / draugr / dragon wildcard folders) + "sets".
std::vector<std::string> anim_builtin_lines(const std::string &which);

struct AnimConvertExtra {
    std::string meshes_bsa;  // "extend" lines read NIF skeletons from here (Skyrim - Meshes.bsa)
    std::string skip_pak;    // entries whose key this pak already holds are not written (overlay paks)
    std::string base_bsa;    // skeletons that are not in the archive are read from this one (Update.bsa has clips only)
};
int anim_convert(const HkxBsa &bsa, const char *out_pak, const char *report, const char *list,
                 const AnimConvertExtra *extra = nullptr);

}  // namespace oskanim
